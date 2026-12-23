#include "util/paths.h"

#include "util/text.h"

#include <algorithm>
#include <cstdlib>
#include <pwd.h>
#include <unistd.h>

namespace filetype::paths {

namespace {

std::string environment_value(const char *s_name) {
    const char *s_value = std::getenv(s_name);
    return (nullptr == s_value) ? "" : std::string(s_value);
}

std::vector<std::string> absolute_environment_paths(const char *s_name,
                                                    const std::string &s_default) {
    std::string s_value = environment_value(s_name);
    if (s_value.empty()) {
        s_value = s_default;
    }
    std::vector<std::string> o_result;
    for (const std::string &s_item : util::split(s_value, ':')) {
        if (s_item.empty()) {
            continue;
        }
        const std::string s_path = util::expand_user(s_item);
        if (!util::path_is_absolute(s_path)) {
            continue;
        }
        const std::string s_normalized = util::path_normalize(s_path);
        if (std::find(o_result.begin(), o_result.end(), s_normalized) == o_result.end()) {
            o_result.push_back(s_normalized);
        }
    }
    return o_result;
}

std::string xdg_home(const char *s_variable, const std::string &s_fallback) {
    const std::string s_value = environment_value(s_variable);
    if (!s_value.empty()) {
        const std::string s_path = util::expand_user(s_value);
        if (util::path_is_absolute(s_path)) {
            return util::path_normalize(s_path);
        }
    }
    return home() + "/" + s_fallback;
}

std::string first_desktop_name() {
    const std::string s_desktop = environment_value("XDG_CURRENT_DESKTOP");
    for (const std::string &s_item : util::split(s_desktop, ':')) {
        const std::string s_name = util::trim(s_item);
        if (!s_name.empty()) {
            return s_name;
        }
    }
    return "";
}

bool has_system_data_dir(const std::vector<std::string> &o_directories) {
    for (const std::string &s_directory : o_directories) {
        if ("/usr/share" == s_directory ||
            util::starts_with(s_directory, "/usr/share/") ||
            "/usr/local/share" == s_directory ||
            util::starts_with(s_directory, "/usr/local/share/")) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::string home() {
    const std::string s_home = environment_value("HOME");
    if (!s_home.empty() && util::path_is_absolute(s_home)) {
        return util::path_normalize(s_home);
    }
    const struct passwd *p_entry = ::getpwuid(::getuid());
    if (nullptr != p_entry && nullptr != p_entry->pw_dir && '\0' != p_entry->pw_dir[0]) {
        return util::path_normalize(p_entry->pw_dir);
    }
    return "/";
}

std::string data_home() {
    return xdg_home("XDG_DATA_HOME", ".local/share");
}

std::vector<std::string> data_dirs() {
    return absolute_environment_paths("XDG_DATA_DIRS", "/usr/local/share:/usr/share");
}

std::string config_home() {
    return xdg_home("XDG_CONFIG_HOME", ".config");
}

std::vector<std::string> config_dirs() {
    return absolute_environment_paths("XDG_CONFIG_DIRS", "/etc/xdg");
}

std::string cache_home() {
    return xdg_home("XDG_CACHE_HOME", ".cache");
}

std::vector<std::string> applications_dirs() {
    std::vector<std::string> o_directories;
    o_directories.push_back(data_home() + "/applications");
    o_directories.push_back(data_home() + "/flatpak/exports/share/applications");
    const std::vector<std::string> o_data_dirs = data_dirs();
    for (const std::string &s_directory : o_data_dirs) {
        const std::string s_candidate = s_directory + "/applications";
        if (std::find(o_directories.begin(), o_directories.end(), s_candidate) ==
            o_directories.end()) {
            o_directories.push_back(s_candidate);
        }
    }
    if (has_system_data_dir(o_data_dirs)) {
        const std::string s_candidate = "/var/lib/flatpak/exports/share/applications";
        if (std::find(o_directories.begin(), o_directories.end(), s_candidate) ==
            o_directories.end()) {
            o_directories.push_back(s_candidate);
        }
    }
    return o_directories;
}

std::vector<std::string> metainfo_dirs() {
    std::vector<std::string> o_directories;
    std::vector<std::string> o_bases;
    o_bases.push_back(data_home());
    o_bases.push_back(data_home() + "/flatpak/exports/share");
    const std::vector<std::string> o_data_dirs = data_dirs();
    for (const std::string &s_base : o_data_dirs) {
        o_bases.push_back(s_base);
    }
    if (has_system_data_dir(o_data_dirs)) {
        o_bases.push_back("/var/lib/flatpak/exports/share");
    }
    for (const std::string &s_base : o_bases) {
        for (const char *s_name : {"metainfo", "appdata"}) {
            const std::string s_candidate = s_base + "/" + s_name;
            if (std::find(o_directories.begin(), o_directories.end(), s_candidate) ==
                o_directories.end()) {
                o_directories.push_back(s_candidate);
            }
        }
    }
    return o_directories;
}

std::vector<std::string> mime_data_dirs() {
    std::vector<std::string> o_directories;
    o_directories.push_back(data_home() + "/mime");
    for (const std::string &s_directory : data_dirs()) {
        const std::string s_candidate = s_directory + "/mime";
        if (std::find(o_directories.begin(), o_directories.end(), s_candidate) ==
            o_directories.end()) {
            o_directories.push_back(s_candidate);
        }
    }
    return o_directories;
}

std::vector<std::string> mime_packages_dirs() {
    std::vector<std::string> o_result;
    for (const std::string &s_directory : mime_data_dirs()) {
        o_result.push_back(s_directory + "/packages");
    }
    return o_result;
}

std::vector<std::string> mime_types_files() {
    std::vector<std::string> o_files;
    const std::string s_override = environment_value("FILETYPE_MIME_TYPES_FILE");
    if (!s_override.empty()) {
        const std::string s_candidate = util::expand_user(s_override);
        if (util::path_is_absolute(s_candidate)) {
            o_files.push_back(util::path_normalize(s_candidate));
        }
        return o_files;
    }
    for (const char *s_candidate : {"/etc/mime.types", "/etc/httpd/mime.types"}) {
        if (std::find(o_files.begin(), o_files.end(), s_candidate) == o_files.end()) {
            o_files.push_back(s_candidate);
        }
    }
    return o_files;
}

std::string cache_dir() {
    return cache_home() + "/" + PROGRAM_NAME;
}

std::string about_history_path() {
    return cache_dir() + "/about-sites.json";
}

std::string handler_manifest_path() {
    return data_home() + "/" + PROGRAM_NAME + "/" + MANIFEST_NAME;
}

std::string handler_desktop_path() {
    return data_home() + "/applications/" + HANDLER_DESKTOP_ID;
}

std::string handler_icon_path() {
    return data_home() + "/icons/hicolor/scalable/apps/" + std::string(HANDLER_ICON_NAME) + ".svg";
}

std::string nautilus_extension_dir() {
    return data_home() + "/nautilus/extensions";
}

std::string nautilus_extension_path() {
    return nautilus_extension_dir() + "/" + NAUTILUS_EXTENSION_NAME;
}

std::vector<std::string> mimeapps_files() {
    const std::string s_desktop = first_desktop_name();
    const std::string s_desktop_file =
        s_desktop.empty() ? "" : util::to_lower(s_desktop) + "-mimeapps.list";
    std::vector<std::string> o_files;
    auto add_file = [&o_files](const std::string &s_candidate) {
        if (std::find(o_files.begin(), o_files.end(), s_candidate) == o_files.end()) {
            o_files.push_back(s_candidate);
        }
    };
    auto add_base = [&add_file, &s_desktop_file](const std::string &s_base) {
        if (!s_desktop_file.empty()) {
            add_file(s_base + "/" + s_desktop_file);
        }
        add_file(s_base + "/mimeapps.list");
    };
    add_base(config_home());
    for (const std::string &s_directory : config_dirs()) {
        add_base(s_directory);
    }
    add_base(data_home() + "/applications");
    for (const std::string &s_directory : data_dirs()) {
        add_base(s_directory + "/applications");
    }
    return o_files;
}

std::string writable_mimeapps_path() {
    const std::string s_desktop = first_desktop_name();
    if (!s_desktop.empty()) {
        const std::string s_candidate =
            config_home() + "/" + util::to_lower(s_desktop) + "-mimeapps.list";
        if (util::path_is_file(s_candidate)) {
            return s_candidate;
        }
    }
    return config_home() + "/mimeapps.list";
}

}  // namespace filetype::paths
