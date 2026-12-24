#include "integration/desktop_integration.h"

#include "catalog/application_catalog.h"
#include "launch/file_launcher.h"
#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"
#include "version/version.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <dirent.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace filetype::integration {

namespace {

const char *DEFAULT_APPLICATIONS = "Default Applications";

std::string sandbox_refusal() {
    const char *s_require = std::getenv("FILETYPE_INTEGRATION_REQUIRE_SANDBOX");
    if (nullptr == s_require || "1" != std::string(s_require)) {
        return "";
    }
    const char *s_home = std::getenv("HOME");
    if (nullptr == s_home) {
        return "the sandbox guard could not resolve HOME";
    }
    std::string s_home_resolved = util::expand_user(s_home);
    char s_buffer[4096];
    if (nullptr != ::realpath(s_home_resolved.c_str(), s_buffer)) {
        s_home_resolved = s_buffer;
    }
    const char *s_tmp = std::getenv("TMPDIR");
    std::string s_temporary = (nullptr != s_tmp && '\0' != s_tmp[0]) ? s_tmp : "/tmp";
    if (nullptr != ::realpath(s_temporary.c_str(), s_buffer)) {
        s_temporary = s_buffer;
    }
    while (1 < s_temporary.size() && '/' == s_temporary.back()) {
        s_temporary.pop_back();
    }
    if (s_home_resolved == s_temporary ||
        0 == s_home_resolved.compare(0, s_temporary.size() + 1, s_temporary + "/")) {
        return "";
    }
    return "FILETYPE_INTEGRATION_REQUIRE_SANDBOX=1 refuses to write outside the temporary "
           "directory: HOME=" + s_home_resolved;
}

unsigned int file_mode(const std::string &s_path, unsigned int u_default = 0644) {
    struct stat o_status;
    if (0 == ::stat(s_path.c_str(), &o_status)) {
        return static_cast<unsigned int>(o_status.st_mode & 0777);
    }
    return u_default;
}

std::string backup_file(const std::string &s_path, const std::string &s_directory) {
    if (!util::path_is_file(s_path)) {
        return "";
    }
    // create directory
    std::string s_parent;
    for (const std::string &s_part : util::split(s_directory, '/')) {
        if (s_part.empty()) {
            continue;
        }
        s_parent += (s_parent.empty() || '/' == s_parent.back() ? "" : "/") + s_part;
        if ('/' == s_directory[0] && '/' != s_parent[0]) {
            s_parent = "/" + s_parent;
        }
        ::mkdir(s_parent.c_str(), 0755);
    }
    std::string s_target = s_directory + "/" + util::basename(s_path);
    int i_suffix = 1;
    while (util::path_exists(s_target)) {
        s_target = s_directory + "/" + util::basename(s_path) + "." + std::to_string(i_suffix);
        ++i_suffix;
    }
    bool b_ok = false;
    const std::string s_data = util::read_text_file(s_path, b_ok);
    if (!b_ok || !util::write_text_atomic(s_target, s_data, file_mode(s_path))) {
        return "";
    }
    return s_target;
}

std::string now_timestamp() {
    const std::time_t o_now = std::time(nullptr);
    struct tm o_local;
    ::localtime_r(&o_now, &o_local);
    char s_buffer[64];
    std::strftime(s_buffer, sizeof(s_buffer), "%Y-%m-%dT%H:%M:%S%z", &o_local);
    return s_buffer;
}

std::string source_nautilus_extension() {
    const std::string s_executable = util::executable_path();
    if (s_executable.empty()) {
        return "";
    }
    const std::string s_directory = util::dirname(s_executable);
    for (const std::string &s_candidate :
         {s_directory + "/filetype-nautilus.so",
          s_directory + "/../lib/gnome-filetype-integration/filetype-nautilus.so"}) {
        if (util::path_is_file(s_candidate)) {
            return s_candidate;
        }
    }
    return "";
}

// The entry and icon that this program writes are never the user's to restore.
bool is_own_file(const std::string &s_path, const std::string &s_text) {
    bool b_ok = false;
    const std::string s_current = util::read_text_file(s_path, b_ok);
    if (!b_ok) {
        return false;
    }
    if (s_current == s_text) {
        return true;
    }
    const std::map<std::string, std::string> o_values = desktop::parse_desktop_entry(s_path);
    const auto o_class = o_values.find("StartupWMClass");
    const auto o_exec = o_values.find("Exec");
    return o_class != o_values.end() && "filetype" == o_class->second &&
           o_exec != o_values.end() && util::ends_with(o_exec->second, " handle %f");
}

std::string manifest_problem() {
    const std::string s_path = paths::handler_manifest_path();
    if (util::path_exists(s_path)) {
        return "The handler manifest " + s_path + " is damaged.";
    }
    if (is_own_file(paths::handler_desktop_path(), "")) {
        return "The handler manifest " + s_path + " is missing.";
    }
    return "";
}

bool is_unhandled(const std::string &s_mime,
                  const desktop::application_index_c &o_app_index) {
    for (const desktop::installed_application_o &o_application :
         o_app_index.for_mime(s_mime, false)) {
        if (o_application.s_desktop_id != paths::HANDLER_DESKTOP_ID) {
            return false;
        }
    }
    return true;
}

}  // namespace

json::value_c install_result_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("ok", json::value_c::make_boolean(b_ok));
    o_value.set_member("dry_run", json::value_c::make_boolean(b_dry_run));
    o_value.set_member("manifest_path", json::value_c::make_string(s_manifest_path));
    o_value.set_member("desktop_entry", json::value_c::make_string(s_desktop_entry));
    o_value.set_member("icon", json::value_c::make_string(s_icon));
    o_value.set_member("handler_mime_types", json::value_c::make_int(i_handler_mime_types));
    o_value.set_member("defaults_set", json::value_c::make_int(i_defaults_set));
    o_value.set_member("already_handled", json::value_c::make_int(i_already_handled));
    o_value.set_member("nautilus_extension", json::value_c::make_string(s_nautilus_extension));
    json::value_c o_notes_value = json::value_c::make_array();
    for (const std::string &s_note : o_notes) {
        o_notes_value.append_item(json::value_c::make_string(s_note));
    }
    o_value.set_member("notes", o_notes_value);
    json::value_c o_files = json::value_c::make_array();
    for (const std::string &s_file : o_written_files) {
        o_files.append_item(json::value_c::make_string(s_file));
    }
    o_value.set_member("written_files", o_files);
    json::value_c o_commands_value = json::value_c::make_array();
    for (const std::vector<std::string> &o_command : o_commands) {
        json::value_c o_array = json::value_c::make_array();
        for (const std::string &s_argument : o_command) {
            o_array.append_item(json::value_c::make_string(s_argument));
        }
        o_commands_value.append_item(o_array);
    }
    o_value.set_member("commands", o_commands_value);
    return o_value;
}

json::value_c uninstall_result_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("ok", json::value_c::make_boolean(b_ok));
    json::value_c o_files = json::value_c::make_array();
    for (const std::string &s_file : o_removed_files) {
        o_files.append_item(json::value_c::make_string(s_file));
    }
    o_value.set_member("removed_files", o_files);
    o_value.set_member("restored_defaults", json::value_c::make_int(i_restored_defaults));
    o_value.set_member("kept_user_defaults", json::value_c::make_int(i_kept_user_defaults));
    json::value_c o_notes_value = json::value_c::make_array();
    for (const std::string &s_note : o_notes) {
        o_notes_value.append_item(json::value_c::make_string(s_note));
    }
    o_value.set_member("notes", o_notes_value);
    return o_value;
}

json::value_c handler_status_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("installed", json::value_c::make_boolean(b_installed));
    o_value.set_member("manifest_path", json::value_c::make_string(s_manifest_path));
    o_value.set_member("desktop_entry", json::value_c::make_string(s_desktop_entry));
    o_value.set_member("desktop_entry_present",
                       json::value_c::make_boolean(b_desktop_entry_present));
    o_value.set_member("icon_present", json::value_c::make_boolean(b_icon_present));
    o_value.set_member("handler_mime_types", json::value_c::make_int(i_handler_mime_types));
    o_value.set_member("defaults_owned", json::value_c::make_int(i_defaults_owned));
    o_value.set_member("unhandled_types", json::value_c::make_int(i_unhandled_types));
    o_value.set_member("installed_applications",
                       json::value_c::make_int(i_installed_applications));
    o_value.set_member("nautilus_available", json::value_c::make_boolean(b_nautilus_available));
    o_value.set_member("nautilus_installed", json::value_c::make_boolean(b_nautilus_installed));
    o_value.set_member("catalog_applications",
                       json::value_c::make_int(i_catalog_applications));
    json::value_c o_notes_value = json::value_c::make_array();
    for (const std::string &s_note : o_notes) {
        o_notes_value.append_item(json::value_c::make_string(s_note));
    }
    o_value.set_member("notes", o_notes_value);
    return o_value;
}

std::vector<std::string> handler_mime_types(const mime::type_index_c &o_index) {
    static const std::set<std::string> TOP_LEVEL = {"application", "audio", "chemical", "font",
                                                    "image",       "model", "text",   "video"};
    static const std::set<std::string> MESSAGE_TYPES = {"message/rfc822", "message/global",
                                                        "message/news"};
    std::vector<std::string> o_result;
    std::vector<std::string> o_names;
    for (const auto &o_entry : o_index.types()) {
        o_names.push_back(o_entry.first);
    }
    std::sort(o_names.begin(), o_names.end());
    std::set<std::string> o_seen;
    for (const std::string &s_mime : o_names) {
        const std::string s_canonical = o_index.canonical(s_mime);
        if (util::starts_with(s_canonical, "inode/") ||
            util::starts_with(s_canonical, "x-scheme-handler/") ||
            "application/x-missing-file" == s_canonical) {
            continue;
        }
        const std::string s_top = s_canonical.substr(0, s_canonical.find('/'));
        if (TOP_LEVEL.count(s_top) == 0 && MESSAGE_TYPES.count(s_canonical) == 0) {
            continue;
        }
        if (o_seen.insert(s_canonical).second) {
            o_result.push_back(s_canonical);
        }
    }
    return o_result;
}

std::string desktop_quote(const std::string &s_value) {
    std::string s_escaped = util::replace_all(s_value, "%", "%%");
    bool b_needs_quote = false;
    for (const char c : s_escaped) {
        if (' ' == c || '\t' == c || '\n' == c || '\r' == c || '"' == c || '\'' == c ||
            '\\' == c || '$' == c || '`' == c) {
            b_needs_quote = true;
            break;
        }
    }
    if (!b_needs_quote) {
        return s_escaped;
    }
    std::string s_quoted;
    for (const char c : s_escaped) {
        switch (c) {
            case '\\':
                s_quoted += "\\\\";
                break;
            case '"':
                s_quoted += "\\\"";
                break;
            case '$':
                s_quoted += "\\$";
                break;
            case '`':
                s_quoted += "\\`";
                break;
            case '\n':
                s_quoted += "\\n";
                break;
            case '\r':
                s_quoted += "\\r";
                break;
            case '\t':
                s_quoted += "\\t";
                break;
            default:
                s_quoted.push_back(c);
                break;
        }
    }
    return "\"" + s_quoted + "\"";
}

std::string desktop_escape_value(const std::string &s_value) {
    std::string s_result;
    for (const char c : s_value) {
        switch (c) {
            case '\\':
                s_result += "\\\\";
                break;
            case '\n':
                s_result += "\\n";
                break;
            case '\r':
                s_result += "\\r";
                break;
            case '\t':
                s_result += "\\t";
                break;
            default:
                s_result.push_back(c);
                break;
        }
    }
    return s_result;
}

std::string desktop_entry_text(const std::string &s_executable,
                               const std::vector<std::string> &o_mime_types) {
    std::vector<std::string> o_lines = {
        "[Desktop Entry]",
        "Type=Application",
        "Name=Discover Applications…",
        "GenericName=Choose an Application",
        "Comment=Inspect a file and choose the application that opens it",
        "Comment[en_GB]=Inspect a file and choose the application that opens it",
        "Exec=" + desktop_quote(s_executable) + " handle %f",
        "TryExec=" + desktop_escape_value(s_executable),
        "Icon=" + std::string(paths::HANDLER_ICON_NAME),
        "StartupWMClass=filetype",
        "Terminal=false",
        "NoDisplay=true",
        "Categories=Utility;System;",
        "Keywords=file;type;mime;handler;open with;application;",
        "StartupNotify=true",
        "MimeType=" + util::join(o_mime_types, ";") + ";"};
    return util::join(o_lines, "\n") + "\n";
}

std::string icon_text() {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"128\" height=\"128\" "
           "viewBox=\"0 0 128 128\">\n"
           "  <defs>\n"
           "    <linearGradient id=\"paper\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">\n"
           "      <stop offset=\"0\" stop-color=\"#ffffff\"/>\n"
           "      <stop offset=\"1\" stop-color=\"#e8f1fb\"/>\n"
           "    </linearGradient>\n"
           "  </defs>\n"
           "  <rect x=\"4\" y=\"4\" width=\"120\" height=\"120\" rx=\"22\" fill=\"#3584e4\"/>\n"
           "  <path d=\"M34 22h40l22 22v50a8 8 0 0 1-8 8H34a8 8 0 0 1-8-8V30a8 8 0 0 1 8-8z\" "
           "fill=\"url(#paper)\"/>\n"
           "  <path d=\"M74 22l22 22H80a6 6 0 0 1-6-6z\" fill=\"#9fc3ec\"/>\n"
           "  <circle cx=\"82\" cy=\"82\" r=\"18\" fill=\"#1c71d8\" stroke=\"#ffffff\" "
           "stroke-width=\"5\"/>\n"
           "  <path d=\"M95 95l12 12\" stroke=\"#ffffff\" stroke-width=\"7\" "
           "stroke-linecap=\"round\"/>\n"
           "  <path d=\"M76 76a6 6 0 1 1 12 0c0 4-6 5-6 9\" fill=\"none\" stroke=\"#ffffff\" "
           "stroke-width=\"4\" stroke-linecap=\"round\"/>\n"
           "  <circle cx=\"82\" cy=\"91\" r=\"2.5\" fill=\"#ffffff\"/>\n"
           "</svg>\n";
}

json::value_c read_manifest(bool &b_present) {
    b_present = false;
    bool b_ok = false;
    const std::string s_text = util::read_text_file(paths::handler_manifest_path(), b_ok);
    if (!b_ok) {
        return json::value_c::make_object();
    }
    json::value_c o_value;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_value, s_error) || !o_value.is_object()) {
        return json::value_c::make_object();
    }
    b_present = true;
    return o_value;
}

bool nautilus_bindings_available() {
    return !source_nautilus_extension().empty();
}

bool update_desktop_database(const std::string &s_directory) {
    const std::string s_program = util::find_in_path("update-desktop-database");
    if (s_program.empty()) {
        return false;
    }
    const std::string s_target =
        s_directory.empty() ? (paths::data_home() + "/applications") : s_directory;
    if (!util::path_is_dir(s_target)) {
        return false;
    }
    const util::command_result_o o_result = util::run_command({s_program, s_target}, {}, 60);
    return o_result.b_started && 0 == o_result.i_status;
}

mimeapps_editor_c::mimeapps_editor_c(const std::string &s_path)
    : s_path_(s_path.empty() ? paths::writable_mimeapps_path() : s_path) {
    load();
}

void mimeapps_editor_c::load() {
    bool b_ok = false;
    s_original_ = util::read_text_file(s_path_, b_ok);
    if (!b_ok) {
        s_original_.clear();
    }
    s_original_ = util::strip_utf8_bom(s_original_);
    o_lines_.clear();
    std::size_t u_start = 0;
    while (u_start <= s_original_.size()) {
        const std::size_t u_newline = s_original_.find('\n', u_start);
        std::string s_line = (std::string::npos == u_newline)
                                 ? s_original_.substr(u_start)
                                 : s_original_.substr(u_start, u_newline - u_start);
        if (!s_line.empty() && '\r' == s_line.back()) {
            s_line.pop_back();
        }
        if (std::string::npos == u_newline) {
            if (!s_line.empty() || u_start < s_original_.size()) {
                o_lines_.push_back(s_line);
            }
            break;
        }
        o_lines_.push_back(s_line);
        u_start = u_newline + 1;
    }
    rebuild_default_index();
}

std::pair<std::size_t, std::size_t> mimeapps_editor_c::section_bounds(
    const std::string &s_section, bool &b_found) const {
    b_found = false;
    std::size_t u_start = 0;
    for (std::size_t u_index = 0; u_index < o_lines_.size(); ++u_index) {
        if ("[" + s_section + "]" == util::trim(o_lines_[u_index])) {
            u_start = u_index;
            b_found = true;
            break;
        }
    }
    if (!b_found) {
        return {0, 0};
    }
    std::size_t u_end = o_lines_.size();
    for (std::size_t u_index = u_start + 1; u_index < o_lines_.size(); ++u_index) {
        const std::string s_stripped = util::trim(o_lines_[u_index]);
        if (!s_stripped.empty() && '[' == s_stripped.front() && ']' == s_stripped.back()) {
            u_end = u_index;
            break;
        }
    }
    return {u_start, u_end};
}

std::string mimeapps_editor_c::line_key(const std::string &s_line) const {
    const std::string s_stripped = util::trim(s_line);
    if (s_stripped.empty() || '#' == s_stripped[0]) {
        return "";
    }
    const std::size_t u_equals = s_stripped.find('=');
    if (std::string::npos == u_equals) {
        return "";
    }
    return mime::normalize_mime(s_stripped.substr(0, u_equals));
}

void mimeapps_editor_c::rebuild_default_index() {
    o_default_index_.clear();
    o_default_bounds_ = section_bounds(DEFAULT_APPLICATIONS, b_has_default_bounds_);
    if (!b_has_default_bounds_) {
        return;
    }
    for (std::size_t u_index = o_default_bounds_.first + 1; u_index < o_default_bounds_.second;
         ++u_index) {
        const std::string s_key = line_key(o_lines_[u_index]);
        if (!s_key.empty()) {
            o_default_index_[s_key] = u_index;
        }
    }
}

const std::string &mimeapps_editor_c::path() const {
    return s_path_;
}

std::string mimeapps_editor_c::entry(const std::string &s_mime) const {
    const std::string s_key = mime::normalize_mime(s_mime);
    auto o_found = o_default_index_.find(s_key);
    if (o_found == o_default_index_.end()) {
        return "";
    }
    const std::string &s_line = o_lines_[o_found->second];
    const std::size_t u_equals = s_line.find('=');
    if (std::string::npos == u_equals) {
        return "";
    }
    std::vector<std::string> o_applications;
    for (const std::string &s_item : util::split(s_line.substr(u_equals + 1), ';')) {
        const std::string s_clean = util::trim(s_item);
        if (!s_clean.empty()) {
            o_applications.push_back(s_clean);
        }
    }
    return util::join(o_applications, ";");
}

std::string mimeapps_editor_c::get(const std::string &s_mime) const {
    const std::string s_entry = entry(s_mime);
    return s_entry.substr(0, s_entry.find(';'));
}

std::vector<std::string> mimeapps_editor_c::types_with_default(
    const std::string &s_desktop_id) const {
    std::vector<std::string> o_result;
    for (const auto &o_pair : o_default_index_) {
        if (get(o_pair.first) == s_desktop_id) {
            o_result.push_back(o_pair.first);
        }
    }
    return o_result;
}

bool mimeapps_editor_c::set(const std::string &s_mime, const std::string &s_desktop_id) {
    const std::string s_key = mime::normalize_mime(s_mime);
    const std::string s_value = util::trim(s_desktop_id);
    const std::string s_new_line = s_value.empty() ? "" : (s_key + "=" + s_value + ";");
    if (!b_has_default_bounds_) {
        if (s_new_line.empty()) {
            return false;
        }
        if (!o_lines_.empty() && !util::trim(o_lines_.back()).empty()) {
            o_lines_.push_back("");
        }
        const std::size_t u_start = o_lines_.size();
        o_lines_.push_back(std::string("[") + DEFAULT_APPLICATIONS + "]");
        o_lines_.push_back(s_new_line);
        b_has_default_bounds_ = true;
        o_default_bounds_ = {u_start, o_lines_.size()};
        o_default_index_[s_key] = u_start + 1;
        return true;
    }
    auto o_existing = o_default_index_.find(s_key);
    if (o_existing != o_default_index_.end()) {
        const std::size_t u_existing = o_existing->second;
        if (s_new_line.empty()) {
            const std::size_t u_first = o_default_bounds_.first + 1;
            std::size_t u_index = o_default_bounds_.second;
            while (u_index > u_first) {
                --u_index;
                if (line_key(o_lines_[u_index]) == s_key) {
                    o_lines_.erase(o_lines_.begin() + static_cast<long>(u_index));
                }
            }
            rebuild_default_index();
            return true;
        }
        if (o_lines_[u_existing] != s_new_line) {
            o_lines_[u_existing] = s_new_line;
            return true;
        }
        return false;
    }
    if (s_new_line.empty()) {
        return false;
    }
    const std::size_t u_start = o_default_bounds_.first;
    const std::size_t u_end = o_default_bounds_.second;
    std::size_t u_insertion = u_end;
    while (u_insertion > u_start + 1 && util::trim(o_lines_[u_insertion - 1]).empty()) {
        --u_insertion;
    }
    o_lines_.insert(o_lines_.begin() + static_cast<long>(u_insertion), s_new_line);
    o_default_bounds_.second++;
    if (u_insertion < u_end) {
        for (auto &o_pair : o_default_index_) {
            if (o_pair.second >= u_insertion) {
                o_pair.second++;
            }
        }
    }
    o_default_index_[s_key] = u_insertion;
    return true;
}

bool mimeapps_editor_c::save(std::string &s_backup, const std::string &s_backup_directory) {
    s_backup.clear();
    std::vector<std::string> o_original_lines;
    {
        std::size_t u_start = 0;
        while (u_start <= s_original_.size()) {
            const std::size_t u_newline = s_original_.find('\n', u_start);
            std::string s_line = (std::string::npos == u_newline)
                                     ? s_original_.substr(u_start)
                                     : s_original_.substr(u_start, u_newline - u_start);
            if (!s_line.empty() && '\r' == s_line.back()) {
                s_line.pop_back();
            }
            if (std::string::npos == u_newline) {
                if (!s_line.empty() || u_start < s_original_.size()) {
                    o_original_lines.push_back(s_line);
                }
                break;
            }
            o_original_lines.push_back(s_line);
            u_start = u_newline + 1;
        }
    }
    if (o_lines_ == o_original_lines) {
        return true;
    }
    std::string s_new_backup;
    if (!s_backup_directory.empty() && util::path_is_file(s_path_)) {
        s_new_backup = backup_file(s_path_, s_backup_directory);
        if (s_new_backup.empty()) {
            return false;
        }
    }
    std::string s_text = util::join(o_lines_, "\n");
    while (!s_text.empty() && '\n' == s_text.back()) {
        s_text.pop_back();
    }
    s_text += "\n";
    if (!util::write_text_atomic(s_path_, s_text, file_mode(s_path_))) {
        if (!s_new_backup.empty()) {
            ::unlink(s_new_backup.c_str());
        }
        return false;
    }
    s_backup = s_new_backup;
    return true;
}

install_result_o install_handler(const mime::type_index_c &o_index,
                                 const desktop::application_index_c &o_app_index,
                                 bool b_set_defaults, bool b_with_nautilus, bool b_dry_run) {
    install_result_o o_result;
    const std::string s_refusal = sandbox_refusal();
    if (!s_refusal.empty()) {
        o_result.o_notes.push_back(s_refusal);
        return o_result;
    }
    const std::string s_executable = launch::handler_exec_path();
    const std::vector<std::string> o_mime_types = handler_mime_types(o_index);
    const std::string s_desktop_path = paths::handler_desktop_path();
    const std::string s_icon_path = paths::handler_icon_path();
    const std::string s_manifest_path = paths::handler_manifest_path();
    const std::string s_nautilus_path = paths::nautilus_extension_path();
    bool b_manifest_present = false;
    const json::value_c o_manifest = read_manifest(b_manifest_present);
    const bool b_already_installed = b_manifest_present && util::path_is_file(s_desktop_path);
    const std::string s_manifest_problem = b_manifest_present ? "" : manifest_problem();
    std::map<std::string, std::string> o_previous_defaults;
    std::map<std::string, std::string> o_previous_entries;
    std::set<std::string> o_previous_default_types;
    std::map<std::string, std::string> o_backups;
    std::string s_mimeapps_backup;
    if (b_manifest_present) {
        const json::value_c *p_mimeapps_backup = o_manifest.member("mimeapps_backup");
        if (nullptr != p_mimeapps_backup && p_mimeapps_backup->is_string()) {
            s_mimeapps_backup = p_mimeapps_backup->as_string();
        }
        const json::value_c *p_previous = o_manifest.member("previous_defaults");
        if (nullptr != p_previous && p_previous->is_object()) {
            for (const auto &o_pair : p_previous->members()) {
                if (o_pair.second.is_string()) {
                    o_previous_defaults[o_pair.first] = o_pair.second.as_string();
                }
            }
        }
        const json::value_c *p_types = o_manifest.member("default_types");
        if (nullptr != p_types && p_types->is_array()) {
            for (const json::value_c &o_item : p_types->items()) {
                if (o_item.is_string()) {
                    o_previous_default_types.insert(o_item.as_string());
                }
            }
        }
        const json::value_c *p_entries = o_manifest.member("previous_entries");
        if (nullptr != p_entries && p_entries->is_object()) {
            for (const auto &o_pair : p_entries->members()) {
                if (o_pair.second.is_string()) {
                    o_previous_entries[o_pair.first] = o_pair.second.as_string();
                }
            }
        } else {
            // A manifest from an earlier version records only the default.
            for (const std::string &s_mime : o_previous_default_types) {
                o_previous_entries[s_mime] = o_previous_defaults[s_mime];
            }
        }
        const json::value_c *p_backups = o_manifest.member("backups");
        if (nullptr != p_backups && p_backups->is_object()) {
            for (const auto &o_pair : p_backups->members()) {
                if (o_pair.second.is_string()) {
                    o_backups[o_pair.first] = o_pair.second.as_string();
                }
            }
        }
    }
    std::vector<std::pair<std::string, std::string>> o_defaults_to_set;
    int i_handled_count = 0;
    std::vector<std::string> o_notes;
    for (const std::string &s_mime : o_mime_types) {
        const std::string s_current = o_app_index.default_id_for(s_mime);
        if (o_previous_defaults.count(s_mime) == 0) {
            o_previous_defaults[s_mime] =
                (paths::HANDLER_DESKTOP_ID == s_current) ? "" : s_current;
        }
        const desktop::installed_application_o *p_current_entry =
            s_current.empty() ? nullptr : o_app_index.entry(s_current);
        const bool b_broken_default =
            !s_current.empty() && s_current != paths::HANDLER_DESKTOP_ID &&
            (nullptr == p_current_entry || !p_current_entry->b_executable_available);
        if (b_broken_default) {
            o_defaults_to_set.emplace_back(s_mime, paths::HANDLER_DESKTOP_ID);
            o_notes.push_back("Replaced a broken default for " + s_mime + ": " + s_current +
                              " is not installed.");
        } else if (nullptr == p_current_entry && is_unhandled(s_mime, o_app_index)) {
            o_defaults_to_set.emplace_back(s_mime, paths::HANDLER_DESKTOP_ID);
        } else {
            ++i_handled_count;
        }
    }
    if (!b_set_defaults) {
        o_defaults_to_set.clear();
        o_notes.clear();
    }
    std::vector<std::string> o_written = {s_desktop_path, s_icon_path};
    if (b_dry_run) {
        o_result.b_ok = true;
        o_result.b_dry_run = true;
        o_result.s_manifest_path = s_manifest_path;
        o_result.s_desktop_entry = s_desktop_path;
        o_result.s_icon = s_icon_path;
        o_result.i_handler_mime_types = static_cast<int>(o_mime_types.size());
        o_result.i_defaults_set = static_cast<int>(o_defaults_to_set.size());
        o_result.i_already_handled = i_handled_count;
        o_result.o_notes = o_notes;
        o_result.o_written_files = o_written;
        return o_result;
    }
    const std::string s_backups_directory = util::dirname(s_manifest_path) + "/backups";
    std::vector<std::string> o_written_files;
    int i_defaults_changed = 0;
    auto fail_install = [&](const std::string &s_note) {
        o_notes.push_back(s_note);
        o_result.b_ok = false;
        o_result.s_manifest_path = s_manifest_path;
        o_result.s_desktop_entry = s_desktop_path;
        o_result.s_icon = s_icon_path;
        o_result.i_handler_mime_types = static_cast<int>(o_mime_types.size());
        o_result.i_defaults_set = i_defaults_changed;
        o_result.i_already_handled = i_handled_count;
        o_result.o_notes = o_notes;
        o_result.o_written_files = o_written_files;
        return o_result;
    };
    const std::pair<std::string, std::string> o_files[] = {
        {s_desktop_path, desktop_entry_text(s_executable, o_mime_types)},
        {s_icon_path, icon_text()}};
    const bool b_own_entry = is_own_file(o_files[0].first, o_files[0].second);
    for (const auto &o_file : o_files) {
        if (util::path_is_file(o_file.first) && o_backups.count(o_file.first) == 0 &&
            !b_already_installed && !is_own_file(o_file.first, o_file.second)) {
            const std::string s_backup = backup_file(o_file.first, s_backups_directory);
            if (s_backup.empty()) {
                return fail_install("Could not back up " + o_file.first + ".");
            }
            o_backups[o_file.first] = s_backup;
        }
        if (!util::write_text_atomic(o_file.first, o_file.second)) {
            return fail_install("Could not write " + o_file.first + ".");
        }
        o_written_files.push_back(o_file.first);
    }
    mimeapps_editor_c o_editor;
    for (const auto &o_pair : o_defaults_to_set) {
        if (paths::HANDLER_DESKTOP_ID != o_editor.get(o_pair.first)) {
            o_previous_entries[o_pair.first] = o_editor.entry(o_pair.first);
        }
        if (o_editor.set(o_pair.first, o_pair.second)) {
            ++i_defaults_changed;
        }
    }
    std::string s_new_mimeapps_backup;
    if (!o_defaults_to_set.empty() &&
        !o_editor.save(s_new_mimeapps_backup, s_backups_directory)) {
        return fail_install("Could not write " + o_editor.path() + ".");
    }
    if (!s_new_mimeapps_backup.empty()) {
        s_mimeapps_backup = s_new_mimeapps_backup;
    }
    std::string s_nautilus_written;
    const std::string s_nautilus_source = source_nautilus_extension();
    if (b_with_nautilus && !s_nautilus_source.empty()) {
        if (util::path_is_file(s_nautilus_path) && o_backups.count(s_nautilus_path) == 0 &&
            !b_already_installed) {
            const std::string s_backup = backup_file(s_nautilus_path, s_backups_directory);
            if (s_backup.empty()) {
                return fail_install("Could not back up " + s_nautilus_path + ".");
            }
            o_backups[s_nautilus_path] = s_backup;
        }
        bool b_ok = false;
        const std::string s_extension = util::read_text_file(s_nautilus_source, b_ok);
        if (!b_ok) {
            return fail_install("Could not read " + s_nautilus_source + ".");
        }
        if (!util::write_text_atomic(s_nautilus_path, s_extension, 0755)) {
            return fail_install("Could not write " + s_nautilus_path + ".");
        }
        o_written_files.push_back(s_nautilus_path);
        s_nautilus_written = s_nautilus_path;
    } else if (b_with_nautilus && s_nautilus_source.empty()) {
        o_notes.push_back(
            "The Nautilus right-click extension is not available in this build; the chooser "
            "is still registered in Open With.");
    }
    json::value_c o_document = json::value_c::make_object();
    o_document.set_member("schema", json::value_c::make_int(1));
    o_document.set_member("tool_version", json::value_c::make_string(version::version_string()));
    o_document.set_member("installed_at", json::value_c::make_string(now_timestamp()));
    o_document.set_member("executable", json::value_c::make_string(s_executable));
    o_document.set_member("handler_desktop_id",
                          json::value_c::make_string(paths::HANDLER_DESKTOP_ID));
    o_document.set_member("mime_types", json::value_c::make_int(o_mime_types.size()));
    o_document.set_member("defaults_set", json::value_c::make_int(o_defaults_to_set.size()));
    json::value_c o_previous_value = json::value_c::make_object();
    for (const auto &o_pair : o_previous_defaults) {
        o_previous_value.set_member(o_pair.first, json::value_c::make_string(o_pair.second));
    }
    o_document.set_member("previous_defaults", o_previous_value);
    json::value_c o_entries_value = json::value_c::make_object();
    for (const auto &o_pair : o_previous_entries) {
        o_entries_value.set_member(o_pair.first, json::value_c::make_string(o_pair.second));
    }
    o_document.set_member("previous_entries", o_entries_value);
    for (const auto &o_pair : o_defaults_to_set) {
        o_previous_default_types.insert(o_pair.first);
    }
    json::value_c o_default_types_value = json::value_c::make_array();
    for (const std::string &s_mime : o_previous_default_types) {
        o_default_types_value.append_item(json::value_c::make_string(s_mime));
    }
    o_document.set_member("default_types", o_default_types_value);
    o_document.set_member("desktop_entry", json::value_c::make_string(s_desktop_path));
    o_document.set_member("icon", json::value_c::make_string(s_icon_path));
    o_document.set_member("nautilus_extension", json::value_c::make_string(s_nautilus_written));
    o_document.set_member("mimeapps", json::value_c::make_string(o_editor.path()));
    o_document.set_member("mimeapps_backup", json::value_c::make_string(s_mimeapps_backup));
    json::value_c o_backups_value = json::value_c::make_object();
    for (const auto &o_pair : o_backups) {
        o_backups_value.set_member(o_pair.first, json::value_c::make_string(o_pair.second));
    }
    o_document.set_member("backups", o_backups_value);
    json::value_c o_written_value = json::value_c::make_array();
    for (const std::string &s_file : o_written_files) {
        o_written_value.append_item(json::value_c::make_string(s_file));
    }
    o_document.set_member("written_files", o_written_value);
    o_document.set_member("already_installed", json::value_c::make_boolean(b_already_installed));
    if (!util::write_text_atomic(s_manifest_path, o_document.to_text() + "\n")) {
        return fail_install("Could not write " + s_manifest_path + ".");
    }
    o_written_files.push_back(s_manifest_path);
    if (update_desktop_database(util::dirname(s_desktop_path))) {
        o_result.o_commands.push_back(
            {util::find_in_path("update-desktop-database"), util::dirname(s_desktop_path)});
    }
    if (!s_manifest_problem.empty() && b_own_entry) {
        o_notes.push_back(s_manifest_problem +
                          " It was written again. The defaults from before the first install "
                          "are unknown, so uninstall clears them.");
    }
    if (b_already_installed) {
        o_notes.push_back("The handler was already installed; its files were refreshed.");
    }
    o_result.b_ok = true;
    o_result.s_manifest_path = s_manifest_path;
    o_result.s_desktop_entry = s_desktop_path;
    o_result.s_icon = s_icon_path;
    o_result.i_handler_mime_types = static_cast<int>(o_mime_types.size());
    o_result.i_defaults_set = i_defaults_changed;
    o_result.i_already_handled = i_handled_count;
    o_result.s_nautilus_extension = s_nautilus_written;
    o_result.o_notes = o_notes;
    o_result.o_written_files = o_written_files;
    return o_result;
}

uninstall_result_o uninstall_handler(bool b_dry_run) {
    uninstall_result_o o_result;
    const std::string s_refusal = sandbox_refusal();
    if (!s_refusal.empty()) {
        o_result.o_notes.push_back(s_refusal);
        return o_result;
    }
    bool b_manifest_present = false;
    const json::value_c o_manifest = read_manifest(b_manifest_present);
    const std::string s_manifest_problem = b_manifest_present ? "" : manifest_problem();
    if (!s_manifest_problem.empty()) {
        o_result.o_notes.push_back(s_manifest_problem +
                                   " Run filetype handler install to write it again, then "
                                   "uninstall.");
        return o_result;
    }
    if (!b_manifest_present) {
        o_result.o_notes.push_back("No handler manifest at " + paths::handler_manifest_path() +
                                   "; nothing to uninstall.");
        return o_result;
    }
    const std::string s_desktop_path = paths::handler_desktop_path();
    const std::string s_icon_path = paths::handler_icon_path();
    const std::string s_nautilus_path = paths::nautilus_extension_path();
    std::map<std::string, std::string> o_previous_defaults;
    const json::value_c *p_previous = o_manifest.member("previous_defaults");
    if (nullptr != p_previous && p_previous->is_object()) {
        for (const auto &o_pair : p_previous->members()) {
            if (o_pair.second.is_string()) {
                o_previous_defaults[o_pair.first] = o_pair.second.as_string();
            }
        }
    }
    std::map<std::string, std::string> o_previous_entries = o_previous_defaults;
    const json::value_c *p_entries = o_manifest.member("previous_entries");
    if (nullptr != p_entries && p_entries->is_object()) {
        o_previous_entries.clear();
        for (const auto &o_pair : p_entries->members()) {
            if (o_pair.second.is_string()) {
                o_previous_entries[o_pair.first] = o_pair.second.as_string();
            }
        }
    }
    std::vector<std::string> o_changed_types;
    const json::value_c *p_changed = o_manifest.member("default_types");
    if (nullptr != p_changed && p_changed->is_array() && !p_changed->items().empty()) {
        for (const json::value_c &o_item : p_changed->items()) {
            if (o_item.is_string()) {
                o_changed_types.push_back(o_item.as_string());
            }
        }
    } else {
        for (const auto &o_pair : o_previous_defaults) {
            o_changed_types.push_back(o_pair.first);
        }
    }
    int i_restored = 0;
    int i_kept = 0;
    mimeapps_editor_c o_editor;
    for (const std::string &s_mime : o_editor.types_with_default(paths::HANDLER_DESKTOP_ID)) {
        if (std::find(o_changed_types.begin(), o_changed_types.end(), s_mime) ==
            o_changed_types.end()) {
            o_changed_types.push_back(s_mime);
        }
    }
    for (const std::string &s_mime : o_changed_types) {
        const std::string s_previous = [&]() {
            auto o_found = o_previous_entries.find(s_mime);
            return (o_found == o_previous_entries.end() ||
                    paths::HANDLER_DESKTOP_ID == o_found->second)
                       ? std::string()
                       : o_found->second;
        }();
        const std::string s_current = o_editor.get(s_mime);
        if (s_current != paths::HANDLER_DESKTOP_ID) {
            if (!s_current.empty()) {
                ++i_kept;
            }
            continue;
        }
        if (o_editor.set(s_mime, s_previous)) {
            ++i_restored;
        }
    }
    const std::string s_backup_directory =
        util::dirname(paths::handler_manifest_path()) + "/backups";
    std::string s_editor_backup;
    if (0 < i_restored && !b_dry_run) {
        if (!o_editor.save(s_editor_backup, s_backup_directory)) {
            o_result.o_notes.push_back("Could not write " + o_editor.path() + ".");
            return o_result;
        }
    }
    std::vector<std::string> o_removed;
    std::map<std::string, std::string> o_backups;
    const json::value_c *p_backups = o_manifest.member("backups");
    if (nullptr != p_backups && p_backups->is_object()) {
        for (const auto &o_pair : p_backups->members()) {
            if (o_pair.second.is_string()) {
                o_backups[o_pair.first] = o_pair.second.as_string();
            }
        }
    }
    for (const std::string &s_path : {s_desktop_path, s_icon_path, s_nautilus_path}) {
        if (!util::path_is_file(s_path)) {
            continue;
        }
        if (b_dry_run) {
            o_removed.push_back(s_path);
            continue;
        }
        ::unlink(s_path.c_str());
        o_removed.push_back(s_path);
    }
    bool b_uninstall_ok = true;
    if (!b_dry_run) {
        auto remove_backup = [](const std::string &s_backup) {
            if (util::path_is_file(s_backup)) {
                ::unlink(s_backup.c_str());
            }
        };
        for (const auto &o_pair : o_backups) {
            if (!util::path_is_file(o_pair.second)) {
                continue;
            }
            if (util::path_exists(o_pair.first)) {
                remove_backup(o_pair.second);
                continue;
            }
            bool b_ok = false;
            const std::string s_data = util::read_text_file(o_pair.second, b_ok);
            if (b_ok && util::write_text_atomic(o_pair.first, s_data, file_mode(o_pair.second))) {
                o_removed.push_back("restored " + o_pair.first);
                remove_backup(o_pair.second);
            } else {
                b_uninstall_ok = false;
                o_result.o_notes.push_back("Could not restore " + o_pair.first + " from " +
                                           o_pair.second + ".");
            }
        }
        if (b_uninstall_ok) {
            const json::value_c *p_mimeapps_backup = o_manifest.member("mimeapps_backup");
            if (nullptr != p_mimeapps_backup && p_mimeapps_backup->is_string()) {
                remove_backup(p_mimeapps_backup->as_string());
            }
            remove_backup(s_editor_backup);
            DIR *p_backup_directory = ::opendir(s_backup_directory.c_str());
            if (nullptr != p_backup_directory) {
                while (const struct dirent *p_entry = ::readdir(p_backup_directory)) {
                    const std::string s_name = p_entry->d_name;
                    if ("." == s_name || ".." == s_name) {
                        continue;
                    }
                    ::unlink((s_backup_directory + "/" + s_name).c_str());
                }
                ::closedir(p_backup_directory);
            }
            update_desktop_database(util::dirname(s_desktop_path));
            if (util::path_is_file(paths::handler_manifest_path())) {
                ::unlink(paths::handler_manifest_path().c_str());
            }
            for (const std::string &s_directory :
                 {s_backup_directory, util::dirname(s_backup_directory),
                  util::dirname(s_icon_path), util::dirname(s_nautilus_path)}) {
                ::rmdir(s_directory.c_str());
            }
        }
    }
    o_result.b_ok = b_uninstall_ok;
    o_result.o_removed_files = o_removed;
    o_result.i_restored_defaults = i_restored;
    o_result.i_kept_user_defaults = i_kept;
    return o_result;
}

handler_status_o handler_status(const mime::type_index_c &o_index,
                                const desktop::application_index_c &o_app_index) {
    handler_status_o o_status;
    bool b_manifest_present = false;
    read_manifest(b_manifest_present);
    const std::string s_desktop_path = paths::handler_desktop_path();
    const std::string s_icon_path = paths::handler_icon_path();
    mimeapps_editor_c o_editor;
    const std::vector<std::string> o_mime_types = handler_mime_types(o_index);
    int i_owned = 0;
    int i_unhandled = 0;
    for (const std::string &s_mime : o_mime_types) {
        if (o_editor.get(s_mime) == paths::HANDLER_DESKTOP_ID) {
            ++i_owned;
        }
        if (is_unhandled(s_mime, o_app_index)) {
            ++i_unhandled;
        }
    }
    int i_catalog_count = 0;
    try {
        i_catalog_count = catalog::application_catalog_c::load().application_count();
    } catch (...) {
        i_catalog_count = 0;
    }
    const bool b_nautilus = nautilus_bindings_available();
    if (!b_manifest_present) {
        const std::string s_manifest_problem = manifest_problem();
        o_status.o_notes.push_back(
            s_manifest_problem.empty()
                ? "Not installed for this user."
                : s_manifest_problem + " Run filetype handler install to write it again.");
    } else if (!util::path_is_file(s_desktop_path)) {
        o_status.o_notes.push_back(
            "A manifest exists, but the desktop entry is gone; run handler install again.");
    } else if (!util::path_is_file(s_icon_path)) {
        o_status.o_notes.push_back(
            "The handler icon is missing; run handler install again.");
    }
    if (!b_nautilus) {
        o_status.o_notes.push_back(
            "The Nautilus extension is not available in this build, so the right-click "
            "extension is not active.");
    }
    o_status.b_installed = b_manifest_present && util::path_is_file(s_desktop_path);
    o_status.s_manifest_path = paths::handler_manifest_path();
    o_status.s_desktop_entry = s_desktop_path;
    o_status.b_desktop_entry_present = util::path_is_file(s_desktop_path);
    o_status.b_icon_present = util::path_is_file(s_icon_path);
    o_status.i_handler_mime_types = static_cast<int>(o_mime_types.size());
    o_status.i_defaults_owned = i_owned;
    o_status.i_unhandled_types = i_unhandled;
    o_status.i_installed_applications = static_cast<int>(o_app_index.entries().size());
    o_status.b_nautilus_available = b_nautilus;
    o_status.b_nautilus_installed = util::path_is_file(paths::nautilus_extension_path());
    o_status.i_catalog_applications = i_catalog_count;
    return o_status;
}

}  // namespace filetype::integration
