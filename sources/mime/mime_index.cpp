#include "mime/mime_index.h"

#include "util/paths.h"
#include "util/text.h"

#include <algorithm>
#include <cctype>
#include <dirent.h>
#include <fnmatch.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace filetype::mime {

namespace {

const std::set<std::string> GENERIC_MIME_TYPES = {
    "application/octet-stream", "application/x-empty", "application/zip",
    "application/x-tar", "application/gzip", "text/plain", "inode/x-empty"};

const std::set<std::string> HANDLER_PARENTS = {
    "text/plain", "application/octet-stream", "application/zip", "application/x-tar",
    "application/gzip", "application/x-bzip2", "application/x-xz", "application/zstd",
    "application/xml", "application/json", "application/pdf"};

const std::vector<std::pair<std::string, std::string>> BUILTIN_ALIASES = {
    {"text/x-php", "application/x-php"},
    {"application/x-httpd-php", "application/x-php"},
    {"text/x-shellscript", "application/x-shellscript"},
    {"text/x-ruby", "application/x-ruby"}};

struct template_type_o {
    const char *s_mime;
    const char *s_description;
    std::vector<std::string> o_extensions;
};

const std::vector<template_type_o> WEB_TEMPLATE_TYPES = {
    {"application/x-jsp", "JavaServer Pages template", {"jsp", "jspx", "jspf"}},
    {"application/x-aspx", "ASP.NET page", {"aspx", "ascx", "asmx", "ashx", "asax"}},
    {"application/x-razor", "Razor view", {"cshtml", "vbhtml"}},
    {"application/x-erb", "Embedded Ruby template", {"erb", "rhtml"}},
    {"application/x-ejs", "Embedded JavaScript template", {"ejs"}},
    {"application/x-handlebars", "Handlebars template", {"hbs", "handlebars"}},
    {"application/x-mustache", "Mustache template", {"mustache"}},
    {"text/x-twig", "Twig template", {"twig"}},
    {"application/x-liquid", "Liquid template", {"liquid"}},
    {"application/x-nunjucks", "Nunjucks template", {"njk", "nunjucks"}},
    {"application/x-jinja2", "Jinja template", {"jinja", "jinja2", "j2"}},
    {"application/x-pug", "Pug template", {"pug", "jade"}},
    {"application/x-haml", "Haml template", {"haml"}},
    {"application/x-slim", "Slim template", {"slim"}},
    {"application/x-coldfusion", "ColdFusion page", {"cfm", "cfml"}},
    {"application/x-vue", "Vue component", {"vue"}},
    {"application/x-svelte", "Svelte component", {"svelte"}},
    {"application/x-astro", "Astro component", {"astro"}},
    {"application/x-asp", "ASP page", {"asp"}},
    {"application/x-jsx", "React JSX source", {"jsx"}},
    {"application/x-tsx", "React TSX source", {}},
    {"application/x-ssi", "Server-side includes page", {"shtml"}}};

const std::vector<template_type_o> AI_MODEL_TYPES = {
    {"application/x-gguf", "GGUF model", {"gguf"}},
    {"application/x-ggml", "GGML model", {"ggml"}},
    {"application/x-safetensors", "Safetensors model", {"safetensors"}},
    {"application/x-onnx", "ONNX model", {"onnx"}},
    {"application/x-tflite", "TensorFlow Lite model", {"tflite"}},
    {"application/x-mlmodel", "Core ML model", {"mlmodel"}},
    {"application/x-keras", "Keras model", {"keras"}},
    {"application/x-pytorch", "PyTorch model", {"pth"}},
    {"application/x-torch-checkpoint", "PyTorch checkpoint", {"ckpt"}}};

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

std::string local_name(const std::string &s_tag) {
    const std::size_t u_colon = s_tag.rfind(':');
    return (std::string::npos == u_colon) ? s_tag : s_tag.substr(u_colon + 1);
}

std::map<std::string, std::string> parse_attributes(const std::string &s_tag) {
    std::map<std::string, std::string> o_attributes;
    std::size_t u_at = 0;
    while (u_at < s_tag.size()) {
        while (u_at < s_tag.size() &&
               !std::isalnum(static_cast<unsigned char>(s_tag[u_at])) && '_' != s_tag[u_at]) {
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

int rule_specificity(const std::string &s_pattern) {
    int i_count = 0;
    for (const char c : s_pattern) {
        if ('*' != c && '?' != c && '[' != c && ']' != c) {
            ++i_count;
        }
    }
    return i_count;
}

std::string rule_extension(const std::string &s_pattern) {
    if (!util::starts_with(s_pattern, "*.")) {
        return "";
    }
    const std::string s_extension = s_pattern.substr(2);
    if (std::string::npos != s_extension.find_first_of("*?[]")) {
        return "";
    }
    return util::to_lower(s_extension);
}

}  // namespace

std::string normalize_mime(const std::string &s_value) {
    if (s_value.empty()) {
        return "";
    }
    std::string s_result = s_value;
    const std::size_t u_semicolon = s_result.find(';');
    if (std::string::npos != u_semicolon) {
        s_result = s_result.substr(0, u_semicolon);
    }
    return util::to_lower(util::trim(s_result));
}

bool is_valid_mime(const std::string &s_value) {
    const std::string s_mime = normalize_mime(s_value);
    const std::size_t u_slash = s_mime.find('/');
    if (std::string::npos == u_slash || 0 == u_slash || s_mime.size() - 1 == u_slash ||
        std::string::npos != s_mime.find('/', u_slash + 1)) {
        return false;
    }
    for (const char c : s_mime) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || '!' == c || '#' == c || '$' == c ||
              '&' == c || '^' == c || '_' == c || '.' == c || '+' == c || '-' == c ||
              '/' == c)) {
            return false;
        }
    }
    return true;
}

bool is_generic_mime(const std::string &s_mime) {
    return GENERIC_MIME_TYPES.count(normalize_mime(s_mime)) > 0;
}

std::string humanize_mime(const std::string &s_mime) {
    const std::string s_value = normalize_mime(s_mime);
    const std::size_t u_slash = s_value.find('/');
    if (std::string::npos == u_slash) {
        return "unknown file type";
    }
    const std::string s_top = s_value.substr(0, u_slash);
    std::string s_subtype = s_value.substr(u_slash + 1);
    s_subtype = util::replace_all(s_subtype, "vnd.", "");
    s_subtype = util::replace_all(s_subtype, "x-", "");
    s_subtype = util::replace_all(s_subtype, "openxmlformats officedocument ", "");
    s_subtype = util::replace_all(s_subtype, "-", " ");
    s_subtype = util::replace_all(s_subtype, ".", " ");
    const std::vector<std::string> o_words = util::split_whitespace(s_subtype);
    if (o_words.empty()) {
        return s_top;
    }
    const std::string s_text = util::join(o_words, " ");
    if ("text" == s_top) {
        return s_text + " text file";
    }
    if ("image" == s_top || "audio" == s_top || "video" == s_top || "font" == s_top ||
        "model" == s_top) {
        return s_text + " " + s_top + " file";
    }
    return s_text;
}

double glob_match_o::confidence() const {
    if (s_extension.empty()) {
        return 0.55;
    }
    if (4 <= s_extension.size()) {
        return 0.9;
    }
    return 0.85;
}

bool glob_rule_matches(const glob_rule_o &o_rule, const std::string &s_basename) {
    const std::string s_candidate =
        o_rule.b_case_sensitive ? s_basename : util::to_lower(s_basename);
    const std::string s_pattern =
        o_rule.b_case_sensitive ? o_rule.s_pattern : util::to_lower(o_rule.s_pattern);
    return 0 == ::fnmatch(s_pattern.c_str(), s_candidate.c_str(), 0);
}

type_index_c type_index_c::load() {
    return load_from(paths::mime_data_dirs(), paths::mime_types_files());
}

type_index_c type_index_c::load_from(const std::vector<std::string> &o_data_dirs,
                                     const std::vector<std::string> &o_mime_types_files) {
    type_index_c o_index;
    o_index.load_globs(o_data_dirs);
    o_index.load_aliases(o_data_dirs);
    o_index.load_subclasses(o_data_dirs);
    std::vector<std::string> o_package_dirs;
    for (const std::string &s_directory : o_data_dirs) {
        o_package_dirs.push_back(s_directory + "/packages");
    }
    o_index.load_packages(o_package_dirs);
    o_index.load_mime_types(o_mime_types_files);
    o_index.load_web_templates();
    o_index.load_ai_models();
    o_index.finalize();
    return o_index;
}

mime_type_info_o &type_index_c::add_type(const std::string &s_mime) {
    auto o_iterator = o_types_.find(s_mime);
    if (o_iterator == o_types_.end()) {
        mime_type_info_o o_info;
        o_info.s_name = s_mime;
        o_iterator = o_types_.emplace(s_mime, o_info).first;
    }
    return o_iterator->second;
}

void type_index_c::record_source(const std::string &s_path) {
    if (std::find(o_source_files_.begin(), o_source_files_.end(), s_path) ==
        o_source_files_.end()) {
        o_source_files_.push_back(s_path);
    }
}

glob_rule_o type_index_c::parse_glob_line(const std::string &s_line, const std::string &s_path,
                                          bool &b_valid) const {
    glob_rule_o o_rule;
    b_valid = false;
    if (std::string::npos != s_line.find(":__NOGLOBS__")) {
        return o_rule;
    }
    const std::size_t u_first = s_line.find(':');
    if (std::string::npos == u_first) {
        return o_rule;
    }
    const std::size_t u_second = s_line.find(':', u_first + 1);
    if (std::string::npos == u_second) {
        return o_rule;
    }
    const std::string s_weight = s_line.substr(0, u_first);
    if (s_weight.empty()) {
        return o_rule;
    }
    for (const char c : s_weight) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            return o_rule;
        }
    }
    try {
        std::size_t u_used = 0;
        o_rule.i_weight = std::stoi(s_weight, &u_used);
        if (u_used != s_weight.size() || 0 > o_rule.i_weight || 100 < o_rule.i_weight) {
            return o_rule;
        }
    } catch (...) {
        return o_rule;
    }
    o_rule.s_mime = normalize_mime(s_line.substr(u_first + 1, u_second - u_first - 1));
    if (!is_valid_mime(o_rule.s_mime)) {
        return o_rule;
    }
    std::string s_remainder = s_line.substr(u_second + 1);
    if (util::ends_with(s_remainder, ":cs")) {
        o_rule.b_case_sensitive = true;
        s_remainder = s_remainder.substr(0, s_remainder.size() - 3);
    } else if (util::ends_with(s_remainder, ":ic")) {
        s_remainder = s_remainder.substr(0, s_remainder.size() - 3);
    }
    if (s_remainder.empty()) {
        return o_rule;
    }
    o_rule.s_pattern = s_remainder;
    o_rule.s_source = s_path;
    b_valid = true;
    return o_rule;
}

void type_index_c::add_glob(const glob_rule_o &o_rule) {
    const std::pair<std::string, std::string> o_key(o_rule.s_pattern, o_rule.s_mime);
    if (o_glob_keys_.count(o_key) > 0) {
        return;
    }
    o_glob_keys_.insert(o_key);
    o_glob_patterns_.insert(o_rule.s_pattern);
    o_globs_.push_back(o_rule);
    add_type(o_rule.s_mime).o_globs.push_back(o_rule);
}

void type_index_c::load_globs(const std::vector<std::string> &o_directories) {
    for (const std::string &s_directory : o_directories) {
        for (const char *s_name : {"globs2", "globs"}) {
            const std::string s_path = s_directory + "/" + s_name;
            if (!util::path_is_file(s_path)) {
                continue;
            }
            record_source(s_path);
            for (const std::string &s_raw : util::read_lines(s_path)) {
                const std::string s_line = util::trim(s_raw);
                if (s_line.empty() || '#' == s_line[0]) {
                    continue;
                }
                bool b_valid = false;
                const glob_rule_o o_rule = parse_glob_line(s_line, s_path, b_valid);
                if (b_valid) {
                    add_glob(o_rule);
                }
            }
            break;
        }
    }
}

void type_index_c::load_aliases(const std::vector<std::string> &o_directories) {
    for (const std::string &s_directory : o_directories) {
        const std::string s_path = s_directory + "/aliases";
        if (!util::path_is_file(s_path)) {
            continue;
        }
        record_source(s_path);
        for (const std::string &s_raw : util::read_lines(s_path)) {
            const std::string s_line = util::trim(s_raw);
            if (s_line.empty() || '#' == s_line[0]) {
                continue;
            }
            const std::vector<std::string> o_parts = util::split_whitespace(s_line);
            if (2 != o_parts.size()) {
                continue;
            }
            const std::string s_alias = normalize_mime(o_parts[0]);
            const std::string s_mime = normalize_mime(o_parts[1]);
            if (is_valid_mime(s_alias) && is_valid_mime(s_mime)) {
                o_aliases_.emplace(s_alias, s_mime);
            }
        }
    }
}

void type_index_c::load_subclasses(const std::vector<std::string> &o_directories) {
    for (const std::string &s_directory : o_directories) {
        const std::string s_path = s_directory + "/subclasses";
        if (!util::path_is_file(s_path)) {
            continue;
        }
        record_source(s_path);
        for (const std::string &s_raw : util::read_lines(s_path)) {
            const std::string s_line = util::trim(s_raw);
            if (s_line.empty() || '#' == s_line[0]) {
                continue;
            }
            const std::vector<std::string> o_parts = util::split_whitespace(s_line);
            if (2 != o_parts.size()) {
                continue;
            }
            const std::string s_child = normalize_mime(o_parts[0]);
            const std::string s_parent = normalize_mime(o_parts[1]);
            if (!is_valid_mime(s_child) || !is_valid_mime(s_parent)) {
                continue;
            }
            std::vector<std::string> &o_parents = o_parents_[s_child];
            if (std::find(o_parents.begin(), o_parents.end(), s_parent) == o_parents.end()) {
                o_parents.push_back(s_parent);
                add_type(s_child).o_parents.push_back(s_parent);
            }
        }
    }
}

void type_index_c::load_packages(const std::vector<std::string> &o_directories) {
    for (const std::string &s_directory : o_directories) {
        if (!util::path_is_dir(s_directory)) {
            continue;
        }
        std::vector<std::string> o_files;
        DIR *p_directory = ::opendir(s_directory.c_str());
        if (nullptr == p_directory) {
            continue;
        }
        while (const struct dirent *p_entry = ::readdir(p_directory)) {
            const std::string s_name = p_entry->d_name;
            if (util::ends_with(s_name, ".xml")) {
                o_files.push_back(s_directory + "/" + s_name);
            }
        }
        ::closedir(p_directory);
        std::sort(o_files.begin(), o_files.end());
        for (const std::string &s_path : o_files) {
            record_source(s_path);
            bool b_ok = false;
            const std::string s_xml_raw = util::read_text_file(s_path, b_ok);
            if (!b_ok) {
                continue;
            }
            const std::string s_xml = strip_xml_comments(s_xml_raw);
            std::size_t u_at = 0;
            while (true) {
                const std::string s_tag = "<mime-type";
                std::size_t u_open = s_xml.find(s_tag, u_at);
                while (std::string::npos != u_open) {
                    const std::size_t u_after = u_open + s_tag.size();
                    if (u_after < s_xml.size()) {
                        const char c_after = s_xml[u_after];
                        if ('>' == c_after || '/' == c_after ||
                            std::isspace(static_cast<unsigned char>(c_after))) {
                            break;
                        }
                    }
                    u_open = s_xml.find(s_tag, u_after);
                }
                if (std::string::npos == u_open) {
                    break;
                }
                const std::size_t u_tag_end = find_xml_tag_end(s_xml, u_open);
                if (std::string::npos == u_tag_end) {
                    break;
                }
                if (s_xml[u_tag_end - 1] == '/') {
                    u_at = u_tag_end + 1;
                    continue;
                }
                const std::size_t u_close = s_xml.find("</mime-type>", u_tag_end);
                if (std::string::npos == u_close) {
                    break;
                }
                const std::string s_open_tag = s_xml.substr(u_open, u_tag_end - u_open + 1);
                const std::map<std::string, std::string> o_attributes = parse_attributes(s_open_tag);
                const auto o_type = o_attributes.find("type");
                if (o_type == o_attributes.end()) {
                    u_at = u_tag_end + 1;
                    continue;
                }
                const std::string s_mime = normalize_mime(o_type->second);
                if (!is_valid_mime(s_mime)) {
                    u_at = u_close + 12;
                    continue;
                }
                mime_type_info_o &o_info = add_type(s_mime);
                if (o_info.s_source.empty()) {
                    o_info.s_source = s_path;
                }
                const std::string s_body = s_xml.substr(u_tag_end + 1, u_close - u_tag_end - 1);
                std::map<std::string, std::string> o_comments;
                std::size_t u_child = 0;
                while (true) {
                    const std::size_t u_child_open = s_body.find('<', u_child);
                    if (std::string::npos == u_child_open) {
                        break;
                    }
                    const std::size_t u_child_end = find_xml_tag_end(s_body, u_child_open);
                    if (std::string::npos == u_child_end) {
                        break;
                    }
                    const std::string s_child_tag =
                        s_body.substr(u_child_open, u_child_end - u_child_open + 1);
                    if (!util::starts_with(s_child_tag, "</")) {
                        std::size_t u_name_start = 1;
                        while (u_name_start < s_child_tag.size() &&
                               (std::isalnum(static_cast<unsigned char>(s_child_tag[u_name_start])) ||
                                '_' == s_child_tag[u_name_start] || ':' == s_child_tag[u_name_start])) {
                            ++u_name_start;
                        }
                        const std::string s_name = local_name(s_child_tag.substr(1, u_name_start - 1));
                        const bool b_self_closing = 1 < s_child_tag.size() &&
                                                    '/' == s_child_tag[s_child_tag.size() - 2];
                        const std::map<std::string, std::string> o_child_attrs =
                            parse_attributes(s_child_tag);
                        std::string s_text = "";
                        std::size_t u_next = u_child_end + 1;
                        if (!b_self_closing) {
                            const std::string s_close = "</" + s_child_tag.substr(1, u_name_start - 1) + ">";
                            const std::size_t u_close_at = s_body.find(s_close, u_child_end + 1);
                            if (std::string::npos != u_close_at) {
                                s_text = util::trim(util::xml_unescape(
                                    s_body.substr(u_child_end + 1, u_close_at - u_child_end - 1)));
                                u_next = u_close_at + s_close.size();
                            }
                        }
                        if ("comment" == s_name) {
                            std::string s_language;
                            for (const auto &o_pair : o_child_attrs) {
                                if (util::ends_with(o_pair.first, "lang")) {
                                    s_language = o_pair.second;
                                }
                            }
                            if (!s_text.empty() && o_comments.count(s_language) == 0) {
                                o_comments[s_language] = s_text;
                            }
                        } else if ("glob" == s_name) {
                            const auto o_pattern = o_child_attrs.find("pattern");
                            if (o_pattern != o_child_attrs.end() && !o_pattern->second.empty()) {
                                glob_rule_o o_rule;
                                o_rule.s_pattern = o_pattern->second;
                                o_rule.s_mime = s_mime;
                                int i_weight = 50;
                                const auto o_weight = o_child_attrs.find("weight");
                                if (o_weight != o_child_attrs.end()) {
                                    try {
                                        std::size_t u_used = 0;
                                        const int i_value =
                                            std::stoi(o_weight->second, &u_used);
                                        if (u_used == o_weight->second.size() &&
                                            0 <= i_value && 100 >= i_value) {
                                            i_weight = i_value;
                                        }
                                    } catch (...) {
                                        i_weight = 50;
                                    }
                                }
                                o_rule.i_weight = i_weight;
                                const auto o_case = o_child_attrs.find("case-sensitive");
                                o_rule.b_case_sensitive =
                                    o_case != o_child_attrs.end() &&
                                    "true" == util::to_lower(o_case->second);
                                o_rule.s_source = o_info.s_source;
                                bool b_exists = false;
                                for (const glob_rule_o &o_existing : o_info.o_globs) {
                                    if (o_existing.s_pattern == o_rule.s_pattern) {
                                        b_exists = true;
                                        break;
                                    }
                                }
                                if (!b_exists) {
                                    o_info.o_globs.push_back(o_rule);
                                }
                            }
                        } else if ("icon" == s_name && o_info.s_icon.empty()) {
                            const auto o_icon = o_child_attrs.find("name");
                            if (o_icon != o_child_attrs.end()) {
                                o_info.s_icon = o_icon->second;
                            }
                        } else if ("generic-icon" == s_name && o_info.s_generic_icon.empty()) {
                            const auto o_icon = o_child_attrs.find("name");
                            if (o_icon != o_child_attrs.end()) {
                                o_info.s_generic_icon = o_icon->second;
                            }
                        } else if ("alias" == s_name) {
                            const auto o_alias = o_child_attrs.find("type");
                            if (o_alias != o_child_attrs.end()) {
                                const std::string s_alias = normalize_mime(o_alias->second);
                                if (is_valid_mime(s_alias) &&
                                    std::find(o_info.o_aliases.begin(), o_info.o_aliases.end(),
                                              s_alias) == o_info.o_aliases.end()) {
                                    o_info.o_aliases.push_back(s_alias);
                                }
                            }
                        } else if ("sub-class-of" == s_name) {
                            const auto o_parent = o_child_attrs.find("type");
                            if (o_parent != o_child_attrs.end()) {
                                const std::string s_parent = normalize_mime(o_parent->second);
                                if (is_valid_mime(s_parent) &&
                                    std::find(o_info.o_parents.begin(), o_info.o_parents.end(),
                                              s_parent) == o_info.o_parents.end()) {
                                    o_info.o_parents.push_back(s_parent);
                                }
                                std::vector<std::string> &o_parents = o_parents_[s_mime];
                                if (is_valid_mime(s_parent) &&
                                    std::find(o_parents.begin(), o_parents.end(), s_parent) ==
                                        o_parents.end()) {
                                    o_parents.push_back(s_parent);
                                }
                            }
                        }
                        u_child = u_next;
                    } else {
                        u_child = u_child_end + 1;
                    }
                }
                if (o_info.s_description.empty()) {
                    auto o_comment = o_comments.find("");
                    if (o_comment == o_comments.end()) {
                        o_comment = o_comments.find("en");
                    }
                    if (o_comment != o_comments.end()) {
                        o_info.s_description = o_comment->second;
                    } else if (!o_comments.empty()) {
                        o_info.s_description = o_comments.begin()->second;
                    }
                }
                u_at = u_close + 12;
            }
        }
    }
}

void type_index_c::load_mime_types(const std::vector<std::string> &o_files) {
    for (const std::string &s_path : o_files) {
        if (!util::path_is_file(s_path)) {
            continue;
        }
        record_source(s_path);
        for (const std::string &s_raw : util::read_lines(s_path)) {
            const std::string s_line = util::trim(s_raw);
            if (s_line.empty() || '#' == s_line[0]) {
                continue;
            }
            const std::vector<std::string> o_parts = util::split_whitespace(s_line);
            if (2 > o_parts.size()) {
                continue;
            }
            const std::string s_mime = normalize_mime(o_parts[0]);
            if (!is_valid_mime(s_mime)) {
                continue;
            }
            add_type(s_mime);
            for (std::size_t u_index = 1; u_index < o_parts.size(); ++u_index) {
                const std::string s_extension = util::to_lower(o_parts[u_index]);
                if (s_extension.empty() ||
                    std::string::npos != s_extension.find_first_of("*?[]/")) {
                    continue;
                }
                glob_rule_o o_rule;
                o_rule.s_pattern = "*." + s_extension;
                o_rule.s_mime = s_mime;
                o_rule.i_weight = 40;
                o_rule.b_case_sensitive = false;
                o_rule.s_source = s_path;
                if (o_glob_patterns_.count(o_rule.s_pattern) == 0) {
                    add_glob(o_rule);
                }
            }
        }
    }
}

void type_index_c::load_web_templates() {
    for (const template_type_o &o_type : WEB_TEMPLATE_TYPES) {
        mime_type_info_o &o_info = add_type(o_type.s_mime);
        if (o_info.s_description.empty()) {
            o_info.s_description = o_type.s_description;
        }
        if (o_info.s_source.empty()) {
            o_info.s_source = "builtin:web-template";
        }
        for (const std::string &s_extension : o_type.o_extensions) {
            glob_rule_o o_rule;
            o_rule.s_pattern = "*." + s_extension;
            o_rule.s_mime = o_type.s_mime;
            o_rule.i_weight = 55;
            o_rule.s_source = "builtin:web-template";
            if (o_glob_keys_.count({o_rule.s_pattern, o_rule.s_mime}) == 0) {
                add_glob(o_rule);
            }
        }
    }
}

void type_index_c::load_ai_models() {
    for (const template_type_o &o_type : AI_MODEL_TYPES) {
        mime_type_info_o &o_info = add_type(o_type.s_mime);
        if (o_info.s_description.empty()) {
            o_info.s_description = o_type.s_description;
        }
        if (o_info.s_source.empty()) {
            o_info.s_source = "builtin:ai-model";
        }
        for (const std::string &s_extension : o_type.o_extensions) {
            glob_rule_o o_rule;
            o_rule.s_pattern = "*." + s_extension;
            o_rule.s_mime = o_type.s_mime;
            o_rule.i_weight = 55;
            o_rule.s_source = "builtin:ai-model";
            if (o_glob_keys_.count({o_rule.s_pattern, o_rule.s_mime}) == 0) {
                add_glob(o_rule);
            }
        }
    }
}

void type_index_c::finalize() {
    for (auto &o_entry : o_types_) {
        mime_type_info_o &o_info = o_entry.second;
        for (const glob_rule_o &o_rule : o_info.o_globs) {
            const std::pair<std::string, std::string> o_key(o_rule.s_pattern, o_rule.s_mime);
            if (o_glob_keys_.count(o_key) == 0) {
                o_glob_keys_.insert(o_key);
                o_glob_patterns_.insert(o_rule.s_pattern);
                o_globs_.push_back(o_rule);
            }
        }
    }
    std::sort(o_globs_.begin(), o_globs_.end(), [](const glob_rule_o &o_left,
                                                   const glob_rule_o &o_right) {
        if (o_left.i_weight != o_right.i_weight) {
            return o_left.i_weight > o_right.i_weight;
        }
        const int i_left = rule_specificity(o_left.s_pattern);
        const int i_right = rule_specificity(o_right.s_pattern);
        if (i_left != i_right) {
            return i_left > i_right;
        }
        if (o_left.s_pattern.size() != o_right.s_pattern.size()) {
            return o_left.s_pattern.size() > o_right.s_pattern.size();
        }
        return o_left.s_mime < o_right.s_mime;
    });
    for (const auto &o_alias : BUILTIN_ALIASES) {
        o_aliases_.emplace(o_alias.first, o_alias.second);
    }
    for (auto &o_entry : o_types_) {
        mime_type_info_o &o_info = o_entry.second;
        if (o_info.s_description.empty()) {
            o_info.s_description = humanize_mime(o_info.s_name);
        }
        for (const std::string &s_alias : o_info.o_aliases) {
            o_aliases_.emplace(s_alias, o_info.s_name);
            auto o_alias_info = o_types_.find(s_alias);
            if (o_alias_info != o_types_.end() && o_alias_info->second.s_description.empty()) {
                o_alias_info->second.s_description = o_info.s_description;
            }
        }
    }
    for (const glob_rule_o &o_rule : o_globs_) {
        const std::string s_extension = rule_extension(o_rule.s_pattern);
        if (s_extension.empty()) {
            continue;
        }
        std::vector<std::string> &o_types = o_extension_map_[s_extension];
        if (std::find(o_types.begin(), o_types.end(), o_rule.s_mime) == o_types.end()) {
            o_types.push_back(o_rule.s_mime);
        }
    }
    for (auto &o_entry : o_extension_map_) {
        std::vector<std::string> &o_types = o_entry.second;
        std::sort(o_types.begin(), o_types.end(), [](const std::string &s_left,
                                                    const std::string &s_right) {
            const bool b_left_generic = GENERIC_MIME_TYPES.count(s_left) > 0;
            const bool b_right_generic = GENERIC_MIME_TYPES.count(s_right) > 0;
            if (b_left_generic != b_right_generic) {
                return !b_left_generic;
            }
            return s_left < s_right;
        });
    }
}

std::string type_index_c::canonical(const std::string &s_mime) const {
    std::string s_current = normalize_mime(s_mime);
    std::set<std::string> o_seen;
    while (o_aliases_.count(s_current) > 0 && o_seen.count(s_current) == 0) {
        o_seen.insert(s_current);
        s_current = o_aliases_.at(s_current);
    }
    return s_current;
}

std::vector<std::string> type_index_c::aliases_for(const std::string &s_mime) const {
    const std::string s_canonical = canonical(s_mime);
    std::vector<std::string> o_result;
    for (const auto &o_entry : o_aliases_) {
        if (o_entry.first != s_canonical && canonical(o_entry.first) == s_canonical) {
            o_result.push_back(o_entry.first);
        }
    }
    std::sort(o_result.begin(), o_result.end());
    return o_result;
}

std::vector<std::string> type_index_c::ancestors(const std::string &s_mime) const {
    std::string s_current = canonical(s_mime);
    std::vector<std::string> o_result;
    std::vector<std::string> o_pending;
    auto o_parents = o_parents_.find(s_current);
    if (o_parents != o_parents_.end()) {
        o_pending = o_parents->second;
    }
    while (!o_pending.empty()) {
        const std::string s_parent = o_pending.front();
        o_pending.erase(o_pending.begin());
        if (s_parent == s_current ||
            std::find(o_result.begin(), o_result.end(), s_parent) != o_result.end()) {
            continue;
        }
        o_result.push_back(s_parent);
        auto o_more = o_parents_.find(s_parent);
        if (o_more != o_parents_.end()) {
            for (const std::string &s_grandparent : o_more->second) {
                o_pending.push_back(s_grandparent);
            }
        }
    }
    return o_result;
}

std::vector<std::string> type_index_c::family(const std::string &s_mime) const {
    const std::string s_canonical = canonical(s_mime);
    std::vector<std::string> o_result = {s_canonical};
    for (const std::string &s_alias : aliases_for(s_canonical)) {
        if (std::find(o_result.begin(), o_result.end(), s_alias) == o_result.end()) {
            o_result.push_back(s_alias);
        }
    }
    for (const std::string &s_parent : ancestors(s_canonical)) {
        if (std::find(o_result.begin(), o_result.end(), s_parent) == o_result.end()) {
            o_result.push_back(s_parent);
        }
    }
    return o_result;
}

std::vector<std::string> type_index_c::handler_family(const std::string &s_mime) const {
    const std::string s_canonical = canonical(s_mime);
    std::vector<std::string> o_result = {s_canonical};
    for (const std::string &s_alias : aliases_for(s_canonical)) {
        if (std::find(o_result.begin(), o_result.end(), s_alias) == o_result.end()) {
            o_result.push_back(s_alias);
        }
    }
    for (const std::string &s_parent : ancestors(s_canonical)) {
        if (HANDLER_PARENTS.count(s_parent) > 0 &&
            std::find(o_result.begin(), o_result.end(), s_parent) == o_result.end()) {
            o_result.push_back(s_parent);
        }
    }
    return o_result;
}

std::string type_index_c::description(const std::string &s_mime) const {
    const std::string s_canonical = canonical(s_mime);
    auto o_info = o_types_.find(s_canonical);
    if (o_info != o_types_.end() && !o_info->second.s_description.empty()) {
        return o_info->second.s_description;
    }
    o_info = o_types_.find(normalize_mime(s_mime));
    if (o_info != o_types_.end() && !o_info->second.s_description.empty()) {
        return o_info->second.s_description;
    }
    return humanize_mime(s_canonical);
}

std::string type_index_c::icon(const std::string &s_mime) const {
    const std::string s_canonical = canonical(s_mime);
    auto o_info = o_types_.find(s_canonical);
    if (o_info != o_types_.end() && !o_info->second.s_icon.empty()) {
        return o_info->second.s_icon;
    }
    return util::replace_all(s_canonical, "/", "-");
}

std::string type_index_c::generic_icon(const std::string &s_mime) const {
    const std::string s_canonical = canonical(s_mime);
    auto o_info = o_types_.find(s_canonical);
    if (o_info != o_types_.end() && !o_info->second.s_generic_icon.empty()) {
        return o_info->second.s_generic_icon;
    }
    return category_generic_icon(category(s_mime));
}

std::vector<glob_match_o> type_index_c::lookup_extension(const std::string &s_filename) const {
    const std::string s_basename = util::basename(s_filename);
    if (s_basename.empty()) {
        return {};
    }
    auto o_cached = o_glob_cache_.find(s_basename);
    if (o_cached != o_glob_cache_.end()) {
        return o_cached->second;
    }
    std::vector<glob_match_o> o_matches;
    for (const glob_rule_o &o_rule : o_globs_) {
        if (!glob_rule_matches(o_rule, s_basename)) {
            continue;
        }
        glob_match_o o_match;
        o_match.s_mime = o_rule.s_mime;
        o_match.s_pattern = o_rule.s_pattern;
        o_match.i_weight = o_rule.i_weight;
        o_match.i_specificity = rule_specificity(o_rule.s_pattern);
        o_match.s_extension = rule_extension(o_rule.s_pattern);
        o_match.s_description = description(o_rule.s_mime);
        o_matches.push_back(o_match);
    }
    std::sort(o_matches.begin(), o_matches.end(), [](const glob_match_o &o_left,
                                                     const glob_match_o &o_right) {
        if (o_left.i_weight != o_right.i_weight) {
            return o_left.i_weight > o_right.i_weight;
        }
        if (o_left.i_specificity != o_right.i_specificity) {
            return o_left.i_specificity > o_right.i_specificity;
        }
        if (o_left.s_pattern.size() != o_right.s_pattern.size()) {
            return o_left.s_pattern.size() > o_right.s_pattern.size();
        }
        return o_left.s_mime < o_right.s_mime;
    });
    std::set<std::string> o_seen;
    std::vector<glob_match_o> o_unique;
    for (const glob_match_o &o_match : o_matches) {
        if (o_seen.count(o_match.s_mime) > 0) {
            continue;
        }
        o_seen.insert(o_match.s_mime);
        o_unique.push_back(o_match);
    }
    o_glob_cache_[s_basename] = o_unique;
    return o_unique;
}

bool type_index_c::lookup_extension_name(const std::string &s_extension,
                                         glob_match_o &o_match) const {
    std::string s_clean = util::to_lower(util::trim(s_extension));
    while (!s_clean.empty() && '.' == s_clean[0]) {
        s_clean.erase(s_clean.begin());
    }
    if (s_clean.empty()) {
        return false;
    }
    const std::vector<glob_match_o> o_matches = lookup_extension("name." + s_clean);
    for (const glob_match_o &o_candidate : o_matches) {
        if (o_candidate.s_extension == s_clean) {
            o_match = o_candidate;
            return true;
        }
    }
    if (!o_matches.empty()) {
        o_match = o_matches[0];
        return true;
    }
    return false;
}

std::vector<std::string> type_index_c::extensions_for(const std::string &s_mime) const {
    const std::string s_canonical = canonical(s_mime);
    std::vector<std::string> o_extensions;
    for (const auto &o_entry : o_extension_map_) {
        for (const std::string &s_type : o_entry.second) {
            if (canonical(s_type) == s_canonical) {
                o_extensions.push_back(o_entry.first);
                break;
            }
        }
    }
    std::sort(o_extensions.begin(), o_extensions.end(),
              [](const std::string &s_left, const std::string &s_right) {
                  if (s_left.size() != s_right.size()) {
                      return s_left.size() < s_right.size();
                  }
                  return s_left < s_right;
              });
    return o_extensions;
}

std::string type_index_c::category(const std::string &s_mime) const {
    return category_of(canonical(s_mime));
}

std::size_t type_index_c::type_count() const {
    return o_types_.size();
}

std::size_t type_index_c::extension_count() const {
    return o_extension_map_.size();
}

const std::map<std::string, mime_type_info_o> &type_index_c::types() const {
    return o_types_;
}
const std::map<std::string, std::string> &type_index_c::aliases() const {
    return o_aliases_;
}
const std::map<std::string, std::vector<std::string>> &type_index_c::extension_map() const {
    return o_extension_map_;
}
const std::vector<glob_rule_o> &type_index_c::globs() const {
    return o_globs_;
}
const std::vector<std::string> &type_index_c::source_files() const {
    return o_source_files_;
}
void type_index_c::test_set_aliases(const std::map<std::string, std::string> &o_aliases) {
    o_aliases_ = o_aliases;
}

std::string category_of(const std::string &s_mime) {
    const std::string s_normalized = normalize_mime(s_mime);
    static const std::map<std::string, std::string> CATEGORY_EXACT = {
        {"inode/directory", "directory"},
        {"inode/symlink", "link"},
        {"inode/mount-point", "directory"},
        {"inode/fifo", "special"},
        {"inode/socket", "special"},
        {"inode/chardevice", "special"},
        {"inode/blockdevice", "special"},
        {"application/pdf", "document"},
        {"application/postscript", "document"},
        {"application/rtf", "document"},
        {"application/epub+zip", "ebook"},
        {"application/x-mobipocket-ebook", "ebook"},
        {"application/vnd.amazon.ebook", "ebook"},
        {"application/x-fictionbook+xml", "ebook"},
        {"application/x-msdownload", "executable"},
        {"application/x-executable", "executable"},
        {"application/x-sharedlib", "executable"},
        {"application/x-pie-executable", "executable"},
        {"application/x-elf", "executable"},
        {"application/x-object", "executable"},
        {"application/x-core", "executable"},
        {"application/wasm", "executable"},
        {"application/vnd.microsoft.portable-executable", "executable"},
        {"application/x-ms-ne-executable", "executable"},
        {"application/x-pef-executable", "executable"},
        {"application/x-nintendo-3ds-executable", "executable"},
        {"application/x-ipynb+json", "code"},
        {"application/vnd.apple.keynote", "presentation"},
        {"application/x-shellscript", "code"},
        {"application/javascript", "code"},
        {"application/x-javascript", "code"},
        {"application/json", "data"},
        {"application/xml", "data"},
        {"application/yaml", "data"},
        {"application/toml", "data"},
        {"application/x-sqlite3", "database"},
        {"application/vnd.sqlite3", "database"},
        {"application/x-iso9660-image", "disk-image"},
        {"application/x-raw-disk-image", "disk-image"},
        {"application/x-apple-diskimage", "disk-image"},
        {"application/x-cd-image", "disk-image"},
        {"application/vnd.debian.binary-package", "package"},
        {"application/x-rpm", "package"},
        {"application/vnd.android.package-archive", "package"},
        {"application/x-flatpak", "package"},
        {"application/vnd.snap", "package"},
        {"application/zip", "archive"},
        {"application/gzip", "archive"},
        {"application/x-tar", "archive"},
        {"application/x-7z-compressed", "archive"},
        {"application/x-rar", "archive"},
        {"application/x-bzip2", "archive"},
        {"application/x-xz", "archive"},
        {"application/zstd", "archive"},
        {"application/x-lz4", "archive"},
        {"application/x-lzip", "archive"},
        {"application/vnd.rar", "archive"},
        {"message/rfc822", "email"},
        {"text/calendar", "calendar"},
        {"text/vcard", "contact"},
        {"text/x-vcard", "contact"},
        {"application/vnd.apple.pkpass", "wallet"},
        {"application/vnd.apple.pkpasses", "wallet"}};
    const std::set<std::string> AI_MIMES = {
        "application/x-gguf", "application/x-ggml", "application/x-safetensors",
        "application/x-onnx", "application/x-tflite", "application/x-mlmodel",
        "application/x-keras", "application/x-pytorch", "application/x-torch-checkpoint"};
    const std::set<std::string> WEB_MIMES = {
        "application/x-jsp", "application/x-aspx", "application/x-razor", "application/x-erb",
        "application/x-ejs", "application/x-handlebars", "application/x-mustache",
        "text/x-twig", "application/x-liquid", "application/x-nunjucks",
        "application/x-jinja2", "application/x-pug", "application/x-haml",
        "application/x-slim", "application/x-coldfusion", "application/x-vue",
        "application/x-svelte", "application/x-astro", "application/x-asp",
        "application/x-jsx", "application/x-tsx", "application/x-ssi"};
    if (AI_MIMES.count(s_normalized) > 0) {
        return "ai";
    }
    if (WEB_MIMES.count(s_normalized) > 0) {
        return "code";
    }
    auto o_exact = CATEGORY_EXACT.find(s_normalized);
    if (o_exact != CATEGORY_EXACT.end()) {
        return o_exact->second;
    }
    const std::string s_subtype =
        (std::string::npos == s_normalized.find('/'))
            ? s_normalized
            : s_normalized.substr(s_normalized.find('/') + 1);
    static const std::vector<std::pair<std::string, std::string>> CATEGORY_SUBTYPE = {
        {"wordprocessingml", "document"},
        {"spreadsheetml", "spreadsheet"},
        {"presentationml", "presentation"},
        {"opendocument.text", "document"},
        {"opendocument.spreadsheet", "spreadsheet"},
        {"opendocument.presentation", "presentation"},
        {"opendocument.graphics", "drawing"},
        {"ms-word", "document"},
        {"msword", "document"},
        {"ms-excel", "spreadsheet"},
        {"ms-powerpoint", "presentation"},
        {"sun.xml.writer", "document"},
        {"sun.xml.calc", "spreadsheet"},
        {"sun.xml.impress", "presentation"},
        {"sun.xml.draw", "drawing"},
        {"ms-visio", "drawing"},
        {"portable-executable", "executable"},
        {"-executable", "executable"},
        {"x-compressed-tar", "archive"},
        {"compressed-tar", "archive"},
        {"x-tar", "archive"},
        {"x-7z", "archive"},
        {"x-rar", "archive"},
        {"vnd.rar", "archive"},
        {"x-bzip", "archive"},
        {"x-xz", "archive"},
        {"x-zstd", "archive"},
        {"x-lz4", "archive"},
        {"x-lzip", "archive"},
        {"x-cpio", "archive"},
        {"x-archive", "archive"},
        {"x-compressed", "archive"},
        {"java-archive", "package"},
        {"x-deb", "package"},
        {"appimage", "package"},
        {"x-msi", "package"},
        {"x-krita", "drawing"},
        {"photoshop", "drawing"},
        {"illustrator", "drawing"},
        {"corel-draw", "drawing"},
        {"x-blender", "model"},
        {"autocad", "cad"},
        {"dwg", "cad"},
        {"dxf", "cad"},
        {"stl", "model"},
        {"gcode", "model"},
        {"x-gcode", "model"},
        {"subtitle", "subtitle"},
        {"x-subrip", "subtitle"},
        {"ttml", "subtitle"},
        {"sql", "database"},
        {"x-sqlite", "database"},
        {"csv", "spreadsheet"},
        {"x-python", "code"},
        {"x-csrc", "code"},
        {"x-chdr", "code"},
        {"x-c++src", "code"},
        {"x-c++hdr", "code"},
        {"x-java", "code"},
        {"x-rust", "code"},
        {"x-go", "code"},
        {"x-php", "code"},
        {"x-ruby", "code"},
        {"x-perl", "code"},
        {"x-lua", "code"},
        {"x-shellscript", "code"},
        {"x-markdown", "text"},
        {"x-tex", "text"},
        {"x-latex", "text"},
        {"x-diff", "text"},
        {"x-patch", "text"},
        {"x-config", "text"},
        {"x-desktop", "text"},
        {"x-ini", "text"},
        {"x-log", "text"},
        {"x-nfo", "text"},
        {"x-readme", "text"},
        {"x-compress", "archive"},
        {"x-lz", "archive"}};
    for (const auto &o_pair : CATEGORY_SUBTYPE) {
        if (std::string::npos != s_subtype.find(o_pair.first)) {
            return o_pair.second;
        }
    }
    for (const char *s_prefix : {"image/", "audio/", "video/", "font/", "model/"}) {
        if (util::starts_with(s_normalized, s_prefix)) {
            return std::string(s_prefix).substr(0, std::string(s_prefix).size() - 1);
        }
    }
    if (util::starts_with(s_normalized, "text/")) {
        return "text";
    }
    return "data";
}

std::string category_generic_icon(const std::string &s_category) {
    static const std::map<std::string, std::string> ICONS = {
        {"directory", "folder"},
        {"link", "emblem-symbolic-link"},
        {"text", "text-x-generic"},
        {"code", "text-x-script"},
        {"document", "x-office-document"},
        {"spreadsheet", "x-office-spreadsheet"},
        {"presentation", "x-office-presentation"},
        {"drawing", "image-x-generic"},
        {"image", "image-x-generic"},
        {"audio", "audio-x-generic"},
        {"video", "video-x-generic"},
        {"font", "font-x-generic"},
        {"archive", "package-x-generic"},
        {"package", "package-x-generic"},
        {"executable", "application-x-executable"},
        {"database", "x-office-spreadsheet"},
        {"data", "text-x-generic"},
        {"model", "image-x-generic"},
        {"ai", "applications-science"},
        {"cad", "image-x-generic"},
        {"disk-image", "media-optical"},
        {"ebook", "x-office-document"},
        {"email", "x-office-address-book"},
        {"calendar", "x-office-calendar"},
        {"contact", "x-office-address-book"},
        {"wallet", "x-office-address-book"},
        {"subtitle", "text-x-generic"},
        {"special", "text-x-generic"}};
    auto o_icon = ICONS.find(s_category);
    return (o_icon == ICONS.end()) ? "text-x-generic" : o_icon->second;
}

std::string category_label(const std::string &s_category) {
    static const std::map<std::string, std::string> LABELS = {
        {"directory", "Folder"},
        {"link", "Link"},
        {"text", "Text"},
        {"code", "Source code"},
        {"document", "Document"},
        {"spreadsheet", "Spreadsheet"},
        {"presentation", "Presentation"},
        {"drawing", "Drawing"},
        {"image", "Image"},
        {"audio", "Audio"},
        {"video", "Video"},
        {"font", "Font"},
        {"archive", "Archive"},
        {"package", "Package"},
        {"executable", "Executable"},
        {"database", "Database"},
        {"data", "Data"},
        {"model", "3D model"},
        {"ai", "AI model"},
        {"cad", "CAD drawing"},
        {"disk-image", "Disk image"},
        {"ebook", "Ebook"},
        {"email", "Email"},
        {"calendar", "Calendar"},
        {"contact", "Contact"},
        {"wallet", "Wallet pass"},
        {"subtitle", "Subtitle"},
        {"special", "Special file"}};
    auto o_label = LABELS.find(s_category);
    if (o_label != LABELS.end()) {
        return o_label->second;
    }
    if (s_category.empty()) {
        return s_category;
    }
    std::string s_result = s_category;
    s_result[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s_result[0])));
    return s_result;
}

}  // namespace filetype::mime
