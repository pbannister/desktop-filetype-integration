#include "desktop/desktop_application.h"

#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace filetype::desktop {

namespace {

std::vector<std::string> locale_candidates() {
    const char *p_locale = std::getenv("LC_ALL");
    if (nullptr == p_locale || '\0' == p_locale[0]) {
        p_locale = std::getenv("LC_MESSAGES");
    }
    if (nullptr == p_locale || '\0' == p_locale[0]) {
        p_locale = std::getenv("LANG");
    }
    std::string s_locale = (nullptr == p_locale) ? "" : p_locale;
    const std::size_t u_at = s_locale.find('@');
    const std::string s_modifier =
        (std::string::npos == u_at) ? "" : s_locale.substr(u_at + 1);
    if (std::string::npos != u_at) {
        s_locale = s_locale.substr(0, u_at);
    }
    const std::size_t u_dot = s_locale.find('.');
    if (std::string::npos != u_dot) {
        s_locale = s_locale.substr(0, u_dot);
    }
    const std::string s_base = s_locale;
    if (s_base.empty() || "c" == util::to_lower(s_base) ||
        "posix" == util::to_lower(s_base)) {
        return {};
    }
    const std::size_t u_underscore = s_base.find('_');
    const std::string s_language =
        (std::string::npos == u_underscore) ? s_base : s_base.substr(0, u_underscore);
    std::vector<std::string> o_candidates;
    if (!s_modifier.empty()) {
        o_candidates.push_back(s_base + "@" + s_modifier);
    }
    o_candidates.push_back(s_base);
    if (!s_modifier.empty() && s_language != s_base) {
        o_candidates.push_back(s_language + "@" + s_modifier);
    }
    if (s_language != s_base) {
        o_candidates.push_back(s_language);
    }
    return o_candidates;
}

std::string localized(const std::map<std::string, std::string> &o_values,
                      const std::string &s_key) {
    const std::vector<std::string> o_candidates = locale_candidates();
    for (const std::string &s_candidate : o_candidates) {
        auto o_value = o_values.find(s_key + "[" + s_candidate + "]");
        if (o_value != o_values.end()) {
            return o_value->second;
        }
    }
    auto o_value = o_values.find(s_key);
    if (o_value != o_values.end()) {
        return o_value->second;
    }
    if (o_candidates.empty()) {
        return "";
    }
    for (const auto &o_pair : o_values) {
        if (util::starts_with(o_pair.first, s_key + "[")) {
            return o_pair.second;
        }
    }
    return "";
}

std::string desktop_unescape(const std::string &s_value) {
    std::string s_result;
    for (std::size_t u_at = 0; u_at < s_value.size(); ++u_at) {
        const char c = s_value[u_at];
        if ('\\' == c && u_at + 1 < s_value.size()) {
            const char c_next = s_value[u_at + 1];
            if ('s' == c_next) {
                s_result.push_back(' ');
                ++u_at;
                continue;
            }
            if ('n' == c_next) {
                s_result.push_back('\n');
                ++u_at;
                continue;
            }
            if ('t' == c_next) {
                s_result.push_back('\t');
                ++u_at;
                continue;
            }
            if ('r' == c_next) {
                s_result.push_back('\r');
                ++u_at;
                continue;
            }
            if ('\\' == c_next) {
                s_result.push_back('\\');
                ++u_at;
                continue;
            }
        }
        s_result.push_back(c);
    }
    return s_result;
}

void collect_desktop_files(const std::string &s_directory, std::vector<std::string> &o_files) {
    DIR *p_directory = ::opendir(s_directory.c_str());
    if (nullptr == p_directory) {
        return;
    }
    std::vector<std::string> o_names;
    while (const struct dirent *p_entry = ::readdir(p_directory)) {
        const std::string s_name = p_entry->d_name;
        if ("." == s_name || ".." == s_name) {
            continue;
        }
        o_names.push_back(s_name);
    }
    ::closedir(p_directory);
    std::sort(o_names.begin(), o_names.end());
    for (const std::string &s_name : o_names) {
        const std::string s_path = s_directory + "/" + s_name;
        struct stat o_status;
        if (0 != ::lstat(s_path.c_str(), &o_status)) {
            continue;
        }
        if (S_ISLNK(o_status.st_mode)) {
            struct stat o_target;
            if (0 != ::stat(s_path.c_str(), &o_target) || S_ISDIR(o_target.st_mode)) {
                continue;
            }
            if (util::ends_with(s_name, ".desktop")) {
                o_files.push_back(s_path);
            }
            continue;
        }
        if (S_ISDIR(o_status.st_mode)) {
            collect_desktop_files(s_path, o_files);
        } else if (util::ends_with(s_name, ".desktop")) {
            o_files.push_back(s_path);
        }
    }
}

std::string desktop_id_for(const std::string &s_path, const std::string &s_root) {
    std::string s_relative;
    if (util::starts_with(s_path, s_root + "/")) {
        s_relative = s_path.substr(s_root.size() + 1);
    } else {
        s_relative = util::basename(s_path);
    }
    return util::replace_all(s_relative, "/", "-");
}

std::string strip_xml_comments(const std::string &s_text) {
    std::string s_result;
    std::size_t u_at = 0;
    while (u_at < s_text.size()) {
        const std::size_t u_open = s_text.find("<!--", u_at);
        if (std::string::npos == u_open) {
            s_result.append(s_text, u_at, s_text.size() - u_at);
            break;
        }
        s_result.append(s_text, u_at, u_open - u_at);
        const std::size_t u_close = s_text.find("-->", u_open + 4);
        if (std::string::npos == u_close) {
            break;
        }
        u_at = u_close + 3;
    }
    return s_result;
}

std::size_t find_xml_tag_end(const std::string &s_text, std::size_t u_open) {
    char c_quote = 0;
    for (std::size_t u_at = u_open + 1; u_at < s_text.size(); ++u_at) {
        const char c = s_text[u_at];
        if (0 != c_quote) {
            if (c == c_quote) {
                c_quote = 0;
            }
            continue;
        }
        if ('"' == c || '\'' == c) {
            c_quote = c;
            continue;
        }
        if ('>' == c) {
            return u_at;
        }
    }
    return std::string::npos;
}

std::string local_xml_name(const std::string &s_tag) {
    const std::size_t u_colon = s_tag.rfind(':');
    std::string s_name = (std::string::npos == u_colon) ? s_tag : s_tag.substr(u_colon + 1);
    const std::size_t u_space = s_name.find_first_of(" \t\r\n/>");
    if (std::string::npos != u_space) {
        s_name = s_name.substr(0, u_space);
    }
    return s_name;
}

std::map<std::string, std::string> xml_attributes(const std::string &s_tag) {
    std::map<std::string, std::string> o_attributes;
    std::size_t u_at = 0;
    while (u_at < s_tag.size()) {
        while (u_at < s_tag.size() &&
               !std::isalnum(static_cast<unsigned char>(s_tag[u_at])) && '_' != s_tag[u_at] &&
               ':' != s_tag[u_at] && '-' != s_tag[u_at]) {
            ++u_at;
        }
        if (u_at >= s_tag.size()) {
            break;
        }
        const std::size_t u_name_start = u_at;
        while (u_at < s_tag.size() &&
               (std::isalnum(static_cast<unsigned char>(s_tag[u_at])) || '_' == s_tag[u_at] ||
                ':' == s_tag[u_at] || '-' == s_tag[u_at])) {
            ++u_at;
        }
        const std::string s_name = s_tag.substr(u_name_start, u_at - u_name_start);
        while (u_at < s_tag.size() && std::isspace(static_cast<unsigned char>(s_tag[u_at]))) {
            ++u_at;
        }
        if (u_at >= s_tag.size() || '=' != s_tag[u_at]) {
            continue;
        }
        ++u_at;
        while (u_at < s_tag.size() && std::isspace(static_cast<unsigned char>(s_tag[u_at]))) {
            ++u_at;
        }
        if (u_at >= s_tag.size()) {
            break;
        }
        const char c_quote = s_tag[u_at];
        if ('"' != c_quote && '\'' != c_quote) {
            ++u_at;
            continue;
        }
        ++u_at;
        const std::size_t u_value_start = u_at;
        while (u_at < s_tag.size() && c_quote != s_tag[u_at]) {
            ++u_at;
        }
        o_attributes[s_name] =
            util::xml_unescape(s_tag.substr(u_value_start, u_at - u_value_start));
        if (u_at < s_tag.size()) {
            ++u_at;
        }
    }
    return o_attributes;
}

bool has_xml_attribute(const std::string &s_tag, const std::string &s_name,
                       const std::string &s_value) {
    const std::map<std::string, std::string> o_attributes = xml_attributes(s_tag);
    const auto o_found = o_attributes.find(s_name);
    return o_found != o_attributes.end() && o_found->second == s_value;
}

const std::string NAME_MARKER = "\x01NAME\x01";
const std::string SOURCE_PATH_MARKER = "\x01SOURCE_PATH\x01";

using associations_t = std::map<std::string, std::vector<std::string>>;

bool has_association(const associations_t &o_associations, const std::string &s_mime,
                     const std::string &s_application) {
    const auto o_found = o_associations.find(s_mime);
    return o_found != o_associations.end() &&
           std::find(o_found->second.begin(), o_found->second.end(), s_application) !=
               o_found->second.end();
}

void merge_associations(const std::map<std::string, associations_t> &o_sections,
                        const std::string &s_section, const associations_t &o_decided,
                        associations_t &o_target) {
    const auto o_section = o_sections.find(s_section);
    if (o_section == o_sections.end()) {
        return;
    }
    for (const auto &o_pair : o_section->second) {
        for (const std::string &s_application : o_pair.second) {
            if (!has_association(o_decided, o_pair.first, s_application) &&
                !has_association(o_target, o_pair.first, s_application)) {
                o_target[o_pair.first].push_back(s_application);
            }
        }
    }
}

bool is_identifier(const std::string &s_value) {
    if (s_value.empty() || std::isdigit(static_cast<unsigned char>(s_value[0]))) {
        return false;
    }
    for (const char c : s_value) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || '_' == c)) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::string installed_application_o::purpose() const {
    if (!s_comment.empty()) {
        return s_comment;
    }
    if (!s_generic_name.empty()) {
        return s_generic_name;
    }
    return "Application " + s_name;
}

std::string installed_application_o::visibility() const {
    if (b_hidden) {
        return "hidden";
    }
    if (b_no_display) {
        return "background";
    }
    return "visible";
}

std::vector<std::string> installed_application_o::command_for(
    const std::string &s_path) const {
    return command_for_file(s_exec_line, s_path, s_icon, s_name, s_source_path);
}

json::value_c installed_application_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("kind", json::value_c::make_string("installed"));
    o_value.set_member("desktop_id", json::value_c::make_string(s_desktop_id));
    o_value.set_member("name", json::value_c::make_string(s_name));
    o_value.set_member("purpose", json::value_c::make_string(purpose()));
    o_value.set_member("icon", json::value_c::make_string(s_icon));
    o_value.set_member("executable", json::value_c::make_string(s_executable));
    o_value.set_member("terminal", json::value_c::make_boolean(b_terminal));
    json::value_c o_mimes = json::value_c::make_array();
    for (const std::string &s_mime : o_mime_types) {
        o_mimes.append_item(json::value_c::make_string(s_mime));
    }
    o_value.set_member("mime_types", o_mimes);
    json::value_c o_categories_value = json::value_c::make_array();
    for (const std::string &s_category : o_categories) {
        o_categories_value.append_item(json::value_c::make_string(s_category));
    }
    o_value.set_member("categories", o_categories_value);
    o_value.set_member("visibility", json::value_c::make_string(visibility()));
    o_value.set_member("source_path", json::value_c::make_string(s_source_path));
    o_value.set_member("flatpak_id", json::value_c::make_string(s_flatpak_id));
    o_value.set_member("executable_available", json::value_c::make_boolean(b_executable_available));
    o_value.set_member("match_mime", json::value_c::make_string(s_match_mime));
    o_value.set_member("match_kind", json::value_c::make_string(s_match_kind));
    o_value.set_member("installed", json::value_c::make_boolean(true));
    return o_value;
}

std::map<std::string, std::string> parse_desktop_entry(const std::string &s_path) {
    std::map<std::string, std::string> o_values;
    bool b_ok = false;
    const std::string s_raw = util::read_text_file(s_path, b_ok);
    if (!b_ok) {
        return o_values;
    }
    const std::string s_text = util::strip_utf8_bom(s_raw);
    bool b_in_group = false;
    for (const std::string &s_line : util::split(s_text, '\n')) {
        std::string s_clean = s_line;
        if (!s_clean.empty() && '\r' == s_clean.back()) {
            s_clean.pop_back();
        }
        const std::string s_stripped = util::trim(s_clean);
        if (s_stripped.empty() || '#' == s_stripped[0]) {
            continue;
        }
        if ('[' == s_stripped.front() && ']' == s_stripped.back()) {
            b_in_group = "[Desktop Entry]" == s_stripped;
            continue;
        }
        if (!b_in_group) {
            continue;
        }
        const std::size_t u_equals = s_clean.find('=');
        if (std::string::npos == u_equals) {
            continue;
        }
        const std::string s_key = util::trim(s_clean.substr(0, u_equals));
        const std::string s_value = util::trim(s_clean.substr(u_equals + 1));
        o_values[s_key] = desktop_unescape(s_value);
    }
    return o_values;
}

std::string executable_from_command(const std::string &s_command) {
    const std::vector<std::string> o_parts = util::shell_split(s_command);
    auto first_command_token = [](const std::string &s_text) {
        for (const std::string &s_token : util::shell_split(s_text)) {
            if (!s_token.empty() && '%' == s_token[0]) {
                continue;
            }
            if (!s_token.empty() && '-' == s_token[0]) {
                continue;
            }
            const std::size_t u_equals = s_token.find('=');
            if (std::string::npos != u_equals &&
                is_identifier(s_token.substr(0, u_equals))) {
                continue;
            }
            return s_token;
        }
        return std::string();
    };
    bool b_skip_next = false;
    bool b_in_env = false;
    bool b_split_next = false;
    for (const std::string &s_part : o_parts) {
        if (b_skip_next) {
            b_skip_next = false;
            continue;
        }
        if (!s_part.empty() && '%' == s_part[0]) {
            continue;
        }
        if ("env" == s_part || util::ends_with(s_part, "/env")) {
            b_in_env = true;
            continue;
        }
        if (b_in_env && b_split_next) {
            b_split_next = false;
            const std::string s_token = first_command_token(s_part);
            if (!s_token.empty()) {
                return s_token;
            }
            continue;
        }
        if (b_in_env && util::starts_with(s_part, "--split-string=")) {
            const std::string s_token = first_command_token(s_part.substr(15));
            if (!s_token.empty()) {
                return s_token;
            }
            continue;
        }
        if (b_in_env && util::starts_with(s_part, "-S") && 2 < s_part.size()) {
            const std::string s_token = first_command_token(s_part.substr(2));
            if (!s_token.empty()) {
                return s_token;
            }
            continue;
        }
        if (b_in_env) {
            if ("-u" == s_part || "--unset" == s_part || "-C" == s_part || "--chdir" == s_part ||
                "-a" == s_part || "--argv0" == s_part) {
                b_skip_next = true;
                continue;
            }
            if ("-S" == s_part || "--split-string" == s_part) {
                b_split_next = true;
                continue;
            }
            if (!s_part.empty() && '-' == s_part[0]) {
                continue;
            }
        }
        const std::size_t u_equals = s_part.find('=');
        if (std::string::npos != u_equals &&
            is_identifier(s_part.substr(0, u_equals))) {
            continue;
        }
        b_in_env = false;
        return s_part;
    }
    return "";
}

std::vector<std::string> split_exec_command(const std::string &s_exec_line) {
    std::string s_without = util::replace_all(s_exec_line, "%%", "\x01PERCENT\x01");
    s_without = util::replace_all(s_without, "%i", "{icon}");
    s_without = util::replace_all(s_without, "%c", NAME_MARKER);
    s_without = util::replace_all(s_without, "%k", SOURCE_PATH_MARKER);
    for (const char *s_code : {"%d", "%D", "%n", "%N", "%v", "%m"}) {
        s_without = util::replace_all(s_without, s_code, "");
    }
    for (const char *s_code : {"%f", "%F", "%u", "%U"}) {
        s_without = util::replace_all(s_without, s_code, "{file}");
    }
    std::string s_clean;
    for (std::size_t u_at = 0; u_at < s_without.size(); ++u_at) {
        if ('%' != s_without[u_at]) {
            s_clean.push_back(s_without[u_at]);
            continue;
        }
        if (u_at + 1 < s_without.size()) {
            ++u_at;
        }
    }
    std::vector<std::string> o_parts = util::shell_split(s_clean);
    for (std::string &s_part : o_parts) {
        s_part = util::replace_all(s_part, "\x01PERCENT\x01", "%");
    }
    return o_parts;
}

std::vector<std::string> command_template(const std::string &s_exec_line) {
    return command_for_file(s_exec_line, "{file}");
}

std::vector<std::string> command_for_file(const std::string &s_exec_line,
                                          const std::string &s_path,
                                          const std::string &s_icon,
                                          const std::string &s_name,
                                          const std::string &s_source_path) {
    const std::vector<std::string> o_template = split_exec_command(s_exec_line);
    std::vector<std::string> o_result;
    for (const std::string &s_part : o_template) {
        if ("{icon}" == s_part) {
            if (!s_icon.empty()) {
                o_result.push_back("--icon");
                o_result.push_back(s_icon);
            }
            continue;
        }
        std::string s_value;
        std::size_t u_at = 0;
        while (u_at < s_part.size()) {
            if (0 == s_part.compare(u_at, 6, "{file}")) {
                s_value += s_path;
                u_at += 6;
            } else if (0 == s_part.compare(u_at, 6, "{icon}")) {
                s_value += s_icon;
                u_at += 6;
            } else if (0 == s_part.compare(u_at, NAME_MARKER.size(), NAME_MARKER)) {
                s_value += s_name;
                u_at += NAME_MARKER.size();
            } else if (0 == s_part.compare(u_at, SOURCE_PATH_MARKER.size(), SOURCE_PATH_MARKER)) {
                s_value += s_source_path;
                u_at += SOURCE_PATH_MARKER.size();
            } else {
                s_value.push_back(s_part[u_at]);
                ++u_at;
            }
        }
        if (s_value.empty() && !s_part.empty()) {
            continue;
        }
        o_result.push_back(s_value);
    }
    return o_result;
}

std::set<std::string> current_desktop_names() {
    std::set<std::string> o_names;
    const char *s_desktop = std::getenv("XDG_CURRENT_DESKTOP");
    if (nullptr == s_desktop) {
        return o_names;
    }
    for (const std::string &s_raw : util::split(s_desktop, ':')) {
        const std::string s_name = util::to_lower(util::trim(s_raw));
        if (s_name.empty()) {
            continue;
        }
        o_names.insert(s_name);
        if ("gnome" == s_name || util::starts_with(s_name, "gnome-")) {
            o_names.insert("gnome");
        }
    }
    return o_names;
}

bool entry_is_visible(const std::map<std::string, std::string> &o_values) {
    auto hidden = o_values.find("Hidden");
    if (hidden != o_values.end() && "true" == util::to_lower(hidden->second)) {
        return false;
    }
    auto no_display = o_values.find("NoDisplay");
    if (no_display != o_values.end() && "true" == util::to_lower(no_display->second)) {
        return false;
    }
    const std::set<std::string> o_desktop = current_desktop_names();
    std::set<std::string> o_only;
    auto only = o_values.find("OnlyShowIn");
    if (only != o_values.end()) {
        for (const std::string &s_item : util::split(only->second, ';')) {
            const std::string s_clean = util::to_lower(util::trim(s_item));
            if (!s_clean.empty()) {
                o_only.insert(s_clean);
            }
        }
    }
    if (!o_only.empty()) {
        bool b_match = false;
        for (const std::string &s_name : o_only) {
            if (o_desktop.count(s_name) > 0) {
                b_match = true;
                break;
            }
        }
        if (!b_match) {
            return false;
        }
    }
    auto not_show = o_values.find("NotShowIn");
    if (not_show != o_values.end()) {
        for (const std::string &s_item : util::split(not_show->second, ';')) {
            const std::string s_clean = util::to_lower(util::trim(s_item));
            if (!s_clean.empty() && o_desktop.count(s_clean) > 0) {
                return false;
            }
        }
    }
    return true;
}

std::map<std::string, std::string> appstream_homepages() {
    std::map<std::string, std::string> o_homepages;
    for (const std::string &s_directory : paths::metainfo_dirs()) {
        if (!util::path_is_dir(s_directory)) {
            continue;
        }
        DIR *p_directory = ::opendir(s_directory.c_str());
        if (nullptr == p_directory) {
            continue;
        }
        std::vector<std::string> o_files;
        while (const struct dirent *p_entry = ::readdir(p_directory)) {
            const std::string s_name = p_entry->d_name;
            if (util::ends_with(s_name, ".xml")) {
                o_files.push_back(s_directory + "/" + s_name);
            }
        }
        ::closedir(p_directory);
        std::sort(o_files.begin(), o_files.end());
        for (const std::string &s_path : o_files) {
            bool b_ok = false;
            const std::string s_xml_raw = util::read_text_file(s_path, b_ok);
            if (!b_ok) {
                continue;
            }
            const std::string s_xml = strip_xml_comments(s_xml_raw);
            std::string s_identifier;
            std::string s_homepage;
            std::size_t u_at = 0;
            while (true) {
                const std::size_t u_open = s_xml.find('<', u_at);
                if (std::string::npos == u_open) {
                    break;
                }
                const std::size_t u_end = find_xml_tag_end(s_xml, u_open);
                if (std::string::npos == u_end) {
                    break;
                }
                const std::string s_tag = s_xml.substr(u_open + 1, u_end - u_open - 1);
                if (s_tag.empty() || '/' == s_tag[0] || '?' == s_tag[0] || '!' == s_tag[0]) {
                    u_at = u_end + 1;
                    continue;
                }
                const std::string s_name = local_xml_name(s_tag);
                std::size_t u_next = u_end + 1;
                const std::string s_trimmed_tag = util::trim(s_tag);
                const bool b_self_closing =
                    !s_trimmed_tag.empty() && '/' == s_trimmed_tag.back();
                if (("id" == s_name || "url" == s_name) && !b_self_closing) {
                    const std::string s_close_prefix = "</" + s_name;
                    std::size_t u_close = s_xml.find(s_close_prefix, u_end + 1);
                    while (std::string::npos != u_close) {
                        const std::size_t u_after = u_close + s_close_prefix.size();
                        if (u_after < s_xml.size()) {
                            const char c_after = s_xml[u_after];
                            if ('>' == c_after ||
                                std::isspace(static_cast<unsigned char>(c_after))) {
                                break;
                            }
                        }
                        u_close = s_xml.find(s_close_prefix, u_after);
                    }
                    if (std::string::npos != u_close) {
                        const std::string s_text = util::trim(util::xml_unescape(
                            s_xml.substr(u_end + 1, u_close - u_end - 1)));
                        if ("id" == s_name && s_identifier.empty()) {
                            s_identifier = s_text;
                        } else if ("url" == s_name && s_homepage.empty() &&
                                   has_xml_attribute(s_tag, "type", "homepage")) {
                            s_homepage = s_text;
                        }
                        u_next = s_xml.find('>', u_close);
                        if (std::string::npos == u_next) {
                            break;
                        }
                        ++u_next;
                    }
                }
                u_at = u_next;
            }
            if (s_homepage.empty()) {
                continue;
            }
            if (!s_identifier.empty()) {
                o_homepages.emplace(s_identifier, s_homepage);
                std::string s_stripped = s_identifier;
                if (util::ends_with(s_stripped, ".desktop")) {
                    s_stripped = s_stripped.substr(0, s_stripped.size() - 8);
                    if (!s_stripped.empty()) {
                        o_homepages.emplace(s_stripped, s_homepage);
                    }
                }
            }
        }
    }
    return o_homepages;
}

std::string application_homepage(const installed_application_o &o_application) {
    const std::map<std::string, std::string> o_homepages = appstream_homepages();
    std::vector<std::string> o_keys = {o_application.s_desktop_id};
    std::string s_stem = o_application.s_desktop_id;
    if (util::ends_with(s_stem, ".desktop")) {
        s_stem = s_stem.substr(0, s_stem.size() - 8);
    }
    o_keys.push_back(s_stem);
    o_keys.push_back(o_application.s_flatpak_id);
    for (const std::string &s_key : o_keys) {
        if (s_key.empty()) {
            continue;
        }
        auto o_value = o_homepages.find(s_key);
        if (o_value != o_homepages.end()) {
            return o_value->second;
        }
    }
    return "";
}

std::map<std::string, installed_application_o> discover_desktop_entries(
    const std::vector<std::string> &o_data_dirs, const std::string &s_data_home) {
    std::vector<std::string> o_application_dirs;
    if (!o_data_dirs.empty() || !s_data_home.empty()) {
        const std::string s_home = s_data_home.empty() ? paths::data_home() : s_data_home;
        const std::vector<std::string> o_dirs =
            o_data_dirs.empty() ? paths::data_dirs() : o_data_dirs;
        o_application_dirs.push_back(s_home + "/applications");
        for (const std::string &s_directory : o_dirs) {
            o_application_dirs.push_back(s_directory + "/applications");
        }
    } else {
        o_application_dirs = paths::applications_dirs();
    }
    std::map<std::string, installed_application_o> o_entries;
    std::set<std::string> o_seen_ids;
    for (const std::string &s_root : o_application_dirs) {
        if (!util::path_is_dir(s_root)) {
            continue;
        }
        std::vector<std::string> o_files;
        collect_desktop_files(s_root, o_files);
        for (const std::string &s_path : o_files) {
            const std::string s_desktop_id = desktop_id_for(s_path, s_root);
            if (paths::HANDLER_DESKTOP_ID == s_desktop_id || o_seen_ids.count(s_desktop_id) > 0) {
                continue;
            }
            const std::map<std::string, std::string> o_values = parse_desktop_entry(s_path);
            auto o_type = o_values.find("Type");
            if (o_type != o_values.end() && "Application" != o_type->second) {
                continue;
            }
            auto o_hidden = o_values.find("Hidden");
            if (o_hidden != o_values.end() && "true" == util::to_lower(o_hidden->second)) {
                o_seen_ids.insert(s_desktop_id);
                continue;
            }
            const std::string s_name = localized(o_values, "Name");
            if (s_name.empty()) {
                continue;
            }
            o_seen_ids.insert(s_desktop_id);
            installed_application_o o_app;
            o_app.s_desktop_id = s_desktop_id;
            o_app.s_name = s_name;
            o_app.s_comment = localized(o_values, "Comment");
            o_app.s_generic_name = localized(o_values, "GenericName");
            auto o_icon = o_values.find("Icon");
            o_app.s_icon = (o_icon == o_values.end()) ? "" : o_icon->second;
            auto o_exec = o_values.find("Exec");
            o_app.s_exec_line = (o_exec == o_values.end()) ? "" : o_exec->second;
            auto o_try = o_values.find("TryExec");
            o_app.s_executable =
                (o_try != o_values.end() && !o_try->second.empty())
                    ? o_try->second
                    : executable_from_command(o_app.s_exec_line);
            o_app.b_executable_available = false;
            if (!o_app.s_exec_line.empty() && !o_app.s_executable.empty()) {
                if (util::path_is_absolute(o_app.s_executable)) {
                    o_app.b_executable_available =
                        util::path_is_file(o_app.s_executable) &&
                        0 == ::access(o_app.s_executable.c_str(), X_OK);
                } else {
                    o_app.b_executable_available =
                        !util::find_in_path(o_app.s_executable).empty();
                }
            }
            auto o_mime = o_values.find("MimeType");
            if (o_mime != o_values.end()) {
                for (const std::string &s_item : util::split(o_mime->second, ';')) {
                    const std::string s_mime = mime::normalize_mime(s_item);
                    if (!s_mime.empty()) {
                        o_app.o_mime_types.push_back(s_mime);
                    }
                }
            }
            auto o_categories = o_values.find("Categories");
            if (o_categories != o_values.end()) {
                for (const std::string &s_item : util::split(o_categories->second, ';')) {
                    const std::string s_clean = util::trim(s_item);
                    if (!s_clean.empty()) {
                        o_app.o_categories.push_back(s_clean);
                    }
                }
            }
            auto terminal = o_values.find("Terminal");
            o_app.b_terminal = terminal != o_values.end() &&
                               "true" == util::to_lower(terminal->second);
            auto no_display = o_values.find("NoDisplay");
            o_app.b_no_display = no_display != o_values.end() &&
                                 "true" == util::to_lower(no_display->second);
            o_app.b_hidden = false;
            auto only_show = o_values.find("OnlyShowIn");
            o_app.s_only_show_in = (only_show == o_values.end()) ? "" : only_show->second;
            auto not_show = o_values.find("NotShowIn");
            o_app.s_not_show_in = (not_show == o_values.end()) ? "" : not_show->second;
            o_app.s_source_path = s_path;
            auto flatpak = o_values.find("X-Flatpak");
            o_app.s_flatpak_id = (flatpak == o_values.end()) ? "" : flatpak->second;
            o_entries.emplace(s_desktop_id, o_app);
        }
    }
    return o_entries;
}

std::map<std::string, std::map<std::string, std::vector<std::string>>> read_mimeapps(
    const std::string &s_path) {
    std::map<std::string, std::map<std::string, std::vector<std::string>>> o_sections;
    bool b_ok = false;
    const std::string s_raw = util::read_text_file(s_path, b_ok);
    if (!b_ok) {
        return o_sections;
    }
    const std::string s_text = util::strip_utf8_bom(s_raw);
    std::string s_current;
    for (const std::string &s_raw_line : util::split(s_text, '\n')) {
        std::string s_line = s_raw_line;
        if (!s_line.empty() && '\r' == s_line.back()) {
            s_line.pop_back();
        }
        const std::string s_stripped = util::trim(s_line);
        if (s_stripped.empty() || '#' == s_stripped[0]) {
            continue;
        }
        if ('[' == s_stripped.front() && ']' == s_stripped.back()) {
            s_current = util::trim(s_stripped.substr(1, s_stripped.size() - 2));
            o_sections[s_current];
            continue;
        }
        if (s_current.empty()) {
            continue;
        }
        const std::size_t u_equals = s_stripped.find('=');
        if (std::string::npos == u_equals) {
            continue;
        }
        const std::string s_key = mime::normalize_mime(s_stripped.substr(0, u_equals));
        if (s_key.empty()) {
            continue;
        }
        std::vector<std::string> o_applications;
        for (const std::string &s_item : util::split(s_stripped.substr(u_equals + 1), ';')) {
            const std::string s_clean = util::trim(s_item);
            if (!s_clean.empty()) {
                o_applications.push_back(s_clean);
            }
        }
        std::vector<std::string> &o_existing = o_sections[s_current][s_key];
        if ("Default Applications" == s_current) {
            o_existing = o_applications;
        } else {
            for (const std::string &s_application : o_applications) {
                if (std::find(o_existing.begin(), o_existing.end(), s_application) ==
                    o_existing.end()) {
                    o_existing.push_back(s_application);
                }
            }
        }
    }
    return o_sections;
}

std::vector<std::string> mime_defaults_o::defaults_for(const std::string &s_mime) const {
    auto o_value = o_defaults.find(mime::normalize_mime(s_mime));
    return (o_value == o_defaults.end()) ? std::vector<std::string>() : o_value->second;
}

std::string mime_defaults_o::default_for(const std::string &s_mime) const {
    const std::vector<std::string> o_listed = defaults_for(s_mime);
    return o_listed.empty() ? "" : o_listed[0];
}

mime_defaults_o read_mime_defaults(const std::vector<std::string> &o_files) {
    mime_defaults_o o_result;
    const std::vector<std::string> o_paths = o_files.empty() ? paths::mimeapps_files() : o_files;
    std::set<std::string> o_cleared;
    for (const std::string &s_path : o_paths) {
        const auto o_sections = read_mimeapps(s_path);
        if (o_sections.empty()) {
            continue;
        }
        o_result.o_sources.push_back(s_path);
        auto o_defaults = o_sections.find("Default Applications");
        if (o_defaults != o_sections.end()) {
            for (const auto &o_pair : o_defaults->second) {
                if (o_cleared.count(o_pair.first) > 0) {
                    continue;
                }
                if (o_pair.second.empty()) {
                    o_cleared.insert(o_pair.first);
                }
                std::vector<std::string> &o_listed = o_result.o_defaults[o_pair.first];
                o_listed.insert(o_listed.end(), o_pair.second.begin(), o_pair.second.end());
            }
        }
        // The first file to add or remove an application decides.
        const auto o_added_before = o_result.o_added;
        const auto o_removed_before = o_result.o_removed;
        merge_associations(o_sections, "Added Associations", o_removed_before, o_result.o_added);
        merge_associations(o_sections, "Removed Associations", o_added_before,
                           o_result.o_removed);
    }
    return o_result;
}

std::string gio_default_for_mime(const std::string &s_mime) {
    const char *s_no_gio = std::getenv("FILETYPE_INTEGRATION_NO_GIO");
    if (nullptr != s_no_gio && "1" == std::string(s_no_gio)) {
        return "";
    }
    const std::string s_program = util::find_in_path("gio");
    if (s_program.empty()) {
        return "";
    }
    const util::command_result_o o_result =
        util::run_command({s_program, "mime", mime::normalize_mime(s_mime)},
                          {{"LC_ALL", "C"}}, 10);
    if (!o_result.b_started || 0 != o_result.i_status || o_result.b_output_truncated) {
        return "";
    }
    for (const std::string &s_line : util::split(o_result.s_output, '\n')) {
        const std::string s_trimmed = util::trim(s_line);
        const std::size_t u_separator = s_trimmed.rfind(": ");
        if (util::starts_with(s_trimmed, "Default application for ") &&
            std::string::npos != u_separator) {
            return util::trim(s_trimmed.substr(u_separator + 2));
        }
    }
    return "";
}

application_index_c::application_index_c(const mime::type_index_c &o_index,
                                         bool b_use_gio)
    : o_types_(o_index),
      o_entries_(discover_desktop_entries()),
      o_defaults_(read_mime_defaults()),
      b_use_gio_(b_use_gio) {
    for (const auto &o_entry : o_entries_) {
        for (const std::string &s_mime : o_entry.second.o_mime_types) {
            o_by_mime_[s_mime].push_back(o_entry.first);
        }
    }
}

application_index_c::application_index_c(
    const mime::type_index_c &o_index,
    const std::map<std::string, installed_application_o> &o_entries,
    const mime_defaults_o &o_defaults, bool b_use_gio)
    : o_types_(o_index), o_entries_(o_entries), o_defaults_(o_defaults), b_use_gio_(b_use_gio) {
    for (const auto &o_entry : o_entries_) {
        for (const std::string &s_mime : o_entry.second.o_mime_types) {
            o_by_mime_[s_mime].push_back(o_entry.first);
        }
    }
}

const installed_application_o *application_index_c::entry(
    const std::string &s_desktop_id) const {
    auto o_entry = o_entries_.find(s_desktop_id);
    return (o_entry == o_entries_.end()) ? nullptr : &o_entry->second;
}

std::vector<std::string> application_index_c::default_candidates(
    const std::string &s_mime) const {
    const std::string s_normalized = mime::normalize_mime(s_mime);
    const std::string s_canonical = o_types_.canonical(s_normalized);
    std::vector<std::string> o_candidates = {s_canonical};
    if (s_normalized != s_canonical) {
        o_candidates.push_back(s_normalized);
    }
    for (const std::string &s_alias : o_types_.aliases_for(s_canonical)) {
        if (std::find(o_candidates.begin(), o_candidates.end(), s_alias) == o_candidates.end()) {
            o_candidates.push_back(s_alias);
        }
    }
    return o_candidates;
}

std::vector<std::string> application_index_c::listed_defaults(const std::string &s_mime) const {
    std::vector<std::string> o_result;
    for (const std::string &s_candidate : default_candidates(s_mime)) {
        const std::vector<std::string> o_listed = o_defaults_.defaults_for(s_candidate);
        o_result.insert(o_result.end(), o_listed.begin(), o_listed.end());
    }
    return o_result;
}

const installed_application_o *application_index_c::default_for(
    const std::string &s_mime) const {
    const std::string s_normalized = mime::normalize_mime(s_mime);
    const std::vector<std::string> o_listed = listed_defaults(s_normalized);
    const installed_application_o *p_installed = nullptr;
    for (const std::string &s_listed : o_listed) {
        // The handler is not an entry, so a type it owns has no other default.
        if (paths::HANDLER_DESKTOP_ID == s_listed) {
            return nullptr;
        }
        const installed_application_o *p_application = entry(s_listed);
        if (nullptr != p_application && p_application->b_executable_available) {
            return p_application;
        }
        if (nullptr == p_installed) {
            p_installed = p_application;
        }
    }
    std::string s_desktop_id;
    if (o_listed.empty() && b_use_gio_) {
        auto o_cached = o_gio_defaults_.find(s_normalized);
        if (o_cached == o_gio_defaults_.end()) {
            s_desktop_id = gio_default_for_mime(s_normalized);
            o_gio_defaults_[s_normalized] = s_desktop_id;
        } else {
            s_desktop_id = o_cached->second;
        }
    }
    return o_listed.empty() ? entry(s_desktop_id) : p_installed;
}

std::string application_index_c::default_id_for(const std::string &s_mime) const {
    const installed_application_o *p_application = default_for(s_mime);
    if (nullptr != p_application) {
        return p_application->s_desktop_id;
    }
    const std::vector<std::string> o_listed = listed_defaults(s_mime);
    if (std::find(o_listed.begin(), o_listed.end(), paths::HANDLER_DESKTOP_ID) !=
        o_listed.end()) {
        return paths::HANDLER_DESKTOP_ID;
    }
    return o_listed.empty() ? "" : o_listed[0];
}

std::vector<installed_application_o> application_index_c::for_mime(
    const std::string &s_mime, bool b_include_unavailable) const {
    const std::string s_normalized = mime::normalize_mime(s_mime);
    const std::string s_default_id = default_id_for(s_normalized);
    std::set<std::string> o_seen;
    std::vector<installed_application_o> o_result;
    auto is_removed = [&](const std::string &s_desktop_id) {
        for (const std::string &s_candidate : default_candidates(s_normalized)) {
            auto o_removed = o_defaults_.o_removed.find(s_candidate);
            if (o_removed != o_defaults_.o_removed.end() &&
                std::find(o_removed->second.begin(), o_removed->second.end(), s_desktop_id) !=
                    o_removed->second.end()) {
                return true;
            }
        }
        return false;
    };
    auto append_application = [&](const std::string &s_family_mime,
                                  const std::string &s_desktop_id, bool b_added) {
        if (paths::HANDLER_DESKTOP_ID == s_desktop_id || o_seen.count(s_desktop_id) > 0 ||
            is_removed(s_desktop_id)) {
            return;
        }
        const installed_application_o *p_application = entry(s_desktop_id);
        if (nullptr == p_application) {
            return;
        }
        if (!b_include_unavailable && !p_application->b_executable_available) {
            return;
        }
        o_seen.insert(s_desktop_id);
        installed_application_o o_copy = *p_application;
        o_copy.s_match_mime = s_family_mime;
        const bool b_exact = (s_family_mime == s_normalized);
        if (s_desktop_id == s_default_id) {
            o_copy.s_match_kind = "default";
        } else if (b_added) {
            o_copy.s_match_kind = b_exact ? "added" : "added-ancestor";
        } else {
            o_copy.s_match_kind = b_exact ? "exact" : "ancestor";
        }
        o_result.push_back(o_copy);
    };
    const std::vector<std::string> o_family = o_types_.handler_family(s_normalized);
    for (const std::string &s_family_mime : o_family) {
        auto o_matches = o_by_mime_.find(s_family_mime);
        if (o_matches == o_by_mime_.end()) {
            continue;
        }
        for (const std::string &s_desktop_id : o_matches->second) {
            append_application(s_family_mime, s_desktop_id, false);
        }
    }
    for (const std::string &s_family_mime : o_family) {
        auto o_added = o_defaults_.o_added.find(s_family_mime);
        if (o_added == o_defaults_.o_added.end()) {
            continue;
        }
        for (const std::string &s_desktop_id : o_added->second) {
            append_application(s_family_mime, s_desktop_id, true);
        }
    }
    auto kind_rank = [](const std::string &s_kind) {
        if ("default" == s_kind) {
            return 5;
        }
        if ("exact" == s_kind) {
            return 4;
        }
        if ("added" == s_kind) {
            return 3;
        }
        if ("added-ancestor" == s_kind) {
            return 2;
        }
        if ("ancestor" == s_kind) {
            return 1;
        }
        return 0;
    };
    std::sort(o_result.begin(), o_result.end(),
              [&kind_rank](const installed_application_o &o_left,
                           const installed_application_o &o_right) {
                  const int i_left_rank = kind_rank(o_left.s_match_kind);
                  const int i_right_rank = kind_rank(o_right.s_match_kind);
                  if (i_left_rank != i_right_rank) {
                      return i_left_rank > i_right_rank;
                  }
                  if (o_left.b_executable_available != o_right.b_executable_available) {
                      return o_left.b_executable_available;
                  }
                  return util::to_lower(o_left.s_name) < util::to_lower(o_right.s_name);
              });
    return o_result;
}

bool application_index_c::has_default(const std::string &s_mime) const {
    return nullptr != default_for(s_mime);
}

bool application_index_c::has_any_handler(const std::string &s_mime) const {
    return !for_mime(s_mime, false).empty();
}

std::vector<std::string> application_index_c::unhandled_types() const {
    std::vector<std::string> o_result;
    for (const auto &o_entry : o_types_.types()) {
        if (!has_any_handler(o_entry.first)) {
            o_result.push_back(o_entry.first);
        }
    }
    return o_result;
}

std::vector<installed_application_o> application_index_c::visible_applications() const {
    std::vector<installed_application_o> o_result;
    for (const auto &o_entry : o_entries_) {
        const installed_application_o &o_app = o_entry.second;
        if (paths::HANDLER_DESKTOP_ID == o_app.s_desktop_id) {
            continue;
        }
        std::map<std::string, std::string> o_values;
        o_values["NoDisplay"] = o_app.b_no_display ? "true" : "false";
        o_values["Hidden"] = o_app.b_hidden ? "true" : "false";
        if (!o_app.s_only_show_in.empty()) {
            o_values["OnlyShowIn"] = o_app.s_only_show_in;
        }
        if (!o_app.s_not_show_in.empty()) {
            o_values["NotShowIn"] = o_app.s_not_show_in;
        }
        if (entry_is_visible(o_values)) {
            o_result.push_back(o_app);
        }
    }
    std::sort(o_result.begin(), o_result.end(),
              [](const installed_application_o &o_left, const installed_application_o &o_right) {
                  return util::to_lower(o_left.s_name) < util::to_lower(o_right.s_name);
              });
    return o_result;
}

std::set<std::string> application_index_c::installed_catalog_ids() const {
    std::set<std::string> o_ids;
    for (const auto &o_entry : o_entries_) {
        o_ids.insert(o_entry.first);
        if (!o_entry.second.s_flatpak_id.empty()) {
            o_ids.insert(o_entry.second.s_flatpak_id);
        }
    }
    return o_ids;
}

const mime::type_index_c &application_index_c::types() const {
    return o_types_;
}
const std::map<std::string, installed_application_o> &application_index_c::entries() const {
    return o_entries_;
}
const mime_defaults_o &application_index_c::defaults() const {
    return o_defaults_;
}
bool application_index_c::use_gio() const {
    return b_use_gio_;
}

}  // namespace filetype::desktop
