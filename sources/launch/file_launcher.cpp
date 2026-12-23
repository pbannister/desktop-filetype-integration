#include "launch/file_launcher.h"

#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"

#include <cstdlib>
#include <unistd.h>

namespace filetype::launch {

namespace {

std::string absolute_path(const std::string &s_path) {
    std::string s_absolute = s_path;
    if (!util::path_is_absolute(s_absolute)) {
        char s_buffer[4096];
        if (nullptr != ::getcwd(s_buffer, sizeof(s_buffer))) {
            s_absolute = std::string(s_buffer) + "/" + s_path;
        }
    }
    return util::path_normalize(s_absolute);
}

std::string file_uri(const std::string &s_path) {
    const std::string s_absolute = absolute_path(s_path);
    std::string s_result = "file://";
    static const char *const s_hex = "0123456789ABCDEF";
    for (const unsigned char c : s_absolute) {
        if (std::isalnum(c) || '/' == c || '-' == c || '_' == c || '.' == c || '~' == c) {
            s_result.push_back(static_cast<char>(c));
        } else {
            s_result.push_back('%');
            s_result.push_back(s_hex[(c >> 4) & 0x0f]);
            s_result.push_back(s_hex[c & 0x0f]);
        }
    }
    return s_result;
}

bool no_gio() {
    const char *s_value = std::getenv("FILETYPE_INTEGRATION_NO_GIO");
    return nullptr != s_value && "1" == std::string(s_value);
}

bool exec_has_file_field(const std::string &s_exec_line) {
    for (std::size_t u_at = 0; u_at + 1 < s_exec_line.size(); ++u_at) {
        if ('%' != s_exec_line[u_at]) {
            continue;
        }
        const char c_code = s_exec_line[u_at + 1];
        if ('%' == c_code) {
            ++u_at;
            continue;
        }
        if ('f' == c_code || 'F' == c_code || 'u' == c_code || 'U' == c_code) {
            return true;
        }
    }
    return false;
}

launch_result_o spawn_result(const std::vector<std::string> &o_arguments) {
    launch_result_o o_result;
    if (o_arguments.empty()) {
        o_result.s_message = "No command was produced for this application.";
        return o_result;
    }
    long long i_pid = 0;
    std::string s_error;
    if (!util::spawn_detached(o_arguments, i_pid, s_error)) {
        o_result.o_command = o_arguments;
        o_result.s_message = "Could not start the application: " + s_error;
        return o_result;
    }
    o_result.b_ok = true;
    o_result.o_command = o_arguments;
    o_result.s_message = "Started " + util::basename(o_arguments[0]) + " (pid " +
                         std::to_string(i_pid) + ").";
    o_result.s_method = "spawn";
    return o_result;
}

}  // namespace

json::value_c launch_result_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("ok", json::value_c::make_boolean(b_ok));
    json::value_c o_arguments = json::value_c::make_array();
    for (const std::string &s_argument : o_command) {
        o_arguments.append_item(json::value_c::make_string(s_argument));
    }
    o_value.set_member("command", o_arguments);
    o_value.set_member("message", json::value_c::make_string(s_message));
    o_value.set_member("method", json::value_c::make_string(s_method));
    return o_value;
}

std::optional<std::pair<std::string, std::vector<std::string>>> find_terminal() {
    static const std::vector<std::pair<std::string, std::vector<std::string>>> TERMINALS = {
        {"x-terminal-emulator", {"-e"}}, {"kgx", {"--"}},       {"gnome-terminal", {"--"}},
        {"konsole", {"-e"}},            {"xfce4-terminal", {"-x"}}, {"alacritty", {"-e"}},
        {"kitty", {}},                  {"xterm", {"-e"}}};
    for (const auto &o_terminal : TERMINALS) {
        const std::string s_path = util::find_in_path(o_terminal.first);
        if (!s_path.empty()) {
            return std::make_pair(s_path, o_terminal.second);
        }
    }
    return std::nullopt;
}

std::vector<std::string> app_command(const desktop::installed_application_o &o_application,
                                     const std::string &s_path) {
    std::vector<std::string> o_argv = o_application.command_for(s_path);
    if (o_argv.empty()) {
        return o_argv;
    }
    if (!exec_has_file_field(o_application.s_exec_line)) {
        bool b_found = false;
        for (const std::string &s_argument : o_argv) {
            if (s_argument == s_path) {
                b_found = true;
                break;
            }
        }
        if (!b_found) {
            o_argv.push_back(s_path);
        }
    }
    return o_argv;
}

launch_result_o launch_application(const desktop::installed_application_o &o_application,
                                   const std::string &s_path, bool b_dry_run,
                                   bool b_prefer_terminal) {
    launch_result_o o_result;
    std::vector<std::string> o_argv = app_command(o_application, absolute_path(s_path));
    if (o_argv.empty()) {
        o_result.s_message = o_application.s_name + " has no executable command.";
        return o_result;
    }
    if (!o_application.b_executable_available) {
        o_result.o_command = o_argv;
        o_result.s_message = o_application.s_name + " is registered, but its program (" +
                             (o_application.s_executable.empty() ? "unknown"
                                                                 : o_application.s_executable) +
                             ") was not found.";
        o_result.s_method = "missing";
        return o_result;
    }
    const std::string s_executable = o_application.s_executable;
    const bool b_needs_terminal =
        b_prefer_terminal || o_application.b_terminal ||
        util::ends_with(s_executable, "/vim") || util::ends_with(s_executable, "/nvim") ||
        util::ends_with(s_executable, "/emacs") || util::ends_with(s_executable, "/hx") ||
        util::ends_with(s_executable, "/vim.basic");
    if (b_needs_terminal) {
        const auto o_terminal = find_terminal();
        if (!o_terminal) {
            o_result.o_command = o_argv;
            o_result.s_message = o_application.s_name +
                                 " runs in a terminal, and no terminal emulator was found.";
            o_result.s_method = "terminal";
            return o_result;
        }
        std::vector<std::string> o_wrapped = {o_terminal->first};
        o_wrapped.insert(o_wrapped.end(), o_terminal->second.begin(), o_terminal->second.end());
        o_wrapped.insert(o_wrapped.end(), o_argv.begin(), o_argv.end());
        o_argv = o_wrapped;
    }
    if (b_dry_run) {
        o_result.b_ok = true;
        o_result.o_command = o_argv;
        o_result.s_message = "Dry run: the application was not started.";
        o_result.s_method = "dry-run";
        return o_result;
    }
    return spawn_result(o_argv);
}

launch_result_o open_default(const std::string &s_path, bool b_dry_run) {
    launch_result_o o_result;
    launch_result_o o_gio_failure;
    const std::string s_absolute = absolute_path(s_path);
    const std::string s_gio = util::find_in_path("gio");
    if (!no_gio() && !s_gio.empty()) {
        const std::vector<std::string> o_command = {s_gio, "open", file_uri(s_absolute)};
        if (b_dry_run) {
            o_result.b_ok = true;
            o_result.o_command = o_command;
            o_result.s_message = "Dry run: the default application was not started.";
            o_result.s_method = "dry-run";
            return o_result;
        }
        launch_result_o o_spawned = spawn_result(o_command);
        if (o_spawned.b_ok) {
            o_spawned.s_method = "gio";
            o_spawned.s_message = "Opened with the default application.";
            return o_spawned;
        }
        o_gio_failure = o_spawned;
    }
    const std::string s_xdg_open = util::find_in_path("xdg-open");
    if (s_xdg_open.empty()) {
        if (!o_gio_failure.s_message.empty()) {
            return o_gio_failure;
        }
        o_result.s_message = "No default-opening mechanism is available.";
        return o_result;
    }
    if (b_dry_run) {
        o_result.b_ok = true;
        o_result.o_command = {s_xdg_open, s_absolute};
        o_result.s_message = "Dry run: the default application was not started.";
        o_result.s_method = "dry-run";
        return o_result;
    }
    return spawn_result({s_xdg_open, s_absolute});
}

launch_result_o reveal_in_file_manager(const std::string &s_path, bool b_dry_run) {
    launch_result_o o_result;
    const std::string s_absolute = absolute_path(s_path);
    const bool b_is_dir = util::path_is_dir(s_path);
    const std::string s_directory = b_is_dir ? s_absolute : util::dirname(s_absolute);
    const std::string s_nautilus = util::find_in_path("nautilus");
    launch_result_o o_nautilus_failure;
    if (!s_nautilus.empty()) {
        const std::vector<std::string> o_command =
            b_is_dir ? std::vector<std::string>{s_nautilus, s_absolute}
                     : std::vector<std::string>{s_nautilus, "--select", s_absolute};
        if (b_dry_run) {
            o_result.b_ok = true;
            o_result.o_command = o_command;
            o_result.s_message = "Dry run: the file manager was not started.";
            o_result.s_method = "dry-run";
            return o_result;
        }
        o_nautilus_failure = spawn_result(o_command);
        if (o_nautilus_failure.b_ok) {
            return o_nautilus_failure;
        }
    }
    const std::string s_xdg = util::find_in_path("xdg-open");
    if (!s_xdg.empty()) {
        if (b_dry_run) {
            o_result.b_ok = true;
            o_result.o_command = {s_xdg, s_directory};
            o_result.s_message = "Dry run: the file manager was not started.";
            o_result.s_method = "dry-run";
            return o_result;
        }
        return spawn_result({s_xdg, s_directory});
    }
    if (!o_nautilus_failure.s_message.empty()) {
        return o_nautilus_failure;
    }
    o_result.s_message = "No file manager launcher was found.";
    return o_result;
}

launch_result_o open_as_text(const std::string &s_path,
                             const desktop::application_index_c *p_installed,
                             bool b_dry_run) {
    if (nullptr != p_installed) {
        for (const desktop::installed_application_o &o_application :
             p_installed->for_mime("text/plain")) {
            if (!o_application.b_executable_available) {
                continue;
            }
            const launch_result_o o_result =
                launch_application(o_application, s_path, b_dry_run);
            if (o_result.b_ok) {
                return o_result;
            }
        }
    }
    const std::string s_absolute = absolute_path(s_path);
    launch_result_o o_last_failure;
    for (const char *s_name : {"gnome-text-editor", "gedit", "kate", "mousepad", "xed", "vim",
                               "nano"}) {
        const std::string s_executable = util::find_in_path(s_name);
        if (s_executable.empty()) {
            continue;
        }
        std::vector<std::string> o_command;
        if ("vim" == std::string(s_name) || "nano" == std::string(s_name)) {
            const auto o_terminal = find_terminal();
            if (!o_terminal) {
                continue;
            }
            o_command.push_back(o_terminal->first);
            o_command.insert(o_command.end(), o_terminal->second.begin(), o_terminal->second.end());
            o_command.push_back(s_executable);
            o_command.push_back(s_absolute);
        } else {
            o_command = {s_executable, s_absolute};
        }
        if (b_dry_run) {
            launch_result_o o_result;
            o_result.b_ok = true;
            o_result.o_command = o_command;
            o_result.s_message = "Dry run: the editor was not started.";
            o_result.s_method = "dry-run";
            return o_result;
        }
        launch_result_o o_result = spawn_result(o_command);
        if (o_result.b_ok) {
            return o_result;
        }
        o_last_failure = o_result;
    }
    if (!o_last_failure.s_message.empty()) {
        return o_last_failure;
    }
    launch_result_o o_result;
    o_result.s_message = "No text editor was found.";
    return o_result;
}

std::string command_text(const std::vector<std::string> &o_arguments) {
    std::vector<std::string> o_quoted;
    for (const std::string &s_argument : o_arguments) {
        o_quoted.push_back(util::shell_quote(s_argument));
    }
    return util::join(o_quoted, " ");
}

std::string handler_exec_path() {
    const char *s_override = std::getenv("FILETYPE_EXECUTABLE");
    if (nullptr != s_override) {
        const std::string s_expanded = util::expand_user(s_override);
        if (util::path_is_absolute(s_expanded)) {
            return util::path_normalize(s_expanded);
        }
    }
    const std::string s_which = util::find_in_path("filetype");
    if (!s_which.empty()) {
        return s_which;
    }
    const std::string s_self = util::executable_path();
    if (!s_self.empty() && "filetype" == util::basename(s_self)) {
        return s_self;
    }
    const std::string s_candidate = paths::data_home() + "/bin/filetype";
    if (util::path_is_file(s_candidate)) {
        return s_candidate;
    }
    return "filetype";
}

std::vector<std::string> split_command(const std::string &s_command) {
    return util::shell_split(s_command);
}

}  // namespace filetype::launch
