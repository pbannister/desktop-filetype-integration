#include "catalog/application_catalog.h"

#include "catalog/capability_evidence.h"

#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <regex>
#include <set>
#include <sstream>

namespace filetype::catalog {

bool is_http_url(const std::string &s_url) {
    std::string s_rest;
    if (util::starts_with(s_url, "https://")) {
        s_rest = s_url.substr(8);
    } else if (util::starts_with(s_url, "http://")) {
        s_rest = s_url.substr(7);
    } else {
        return false;
    }
    for (const char c : s_url) {
        const unsigned char u_byte = static_cast<unsigned char>(c);
        if (0x20 >= u_byte || 0x7f == u_byte) {
            return false;
        }
    }
    const std::size_t u_end = s_rest.find_first_of("/?#");
    const std::string s_authority = (std::string::npos == u_end) ? s_rest : s_rest.substr(0, u_end);
    std::string s_host_part = s_authority;
    const std::size_t u_at = s_host_part.rfind('@');
    if (std::string::npos != u_at) {
        s_host_part = s_host_part.substr(u_at + 1);
    }
    std::string s_host;
    if (!s_host_part.empty() && '[' == s_host_part[0]) {
        const std::size_t u_close = s_host_part.find(']');
        if (std::string::npos == u_close || 1 == u_close) {
            return false;
        }
        if (u_close + 1 < s_host_part.size() && ':' != s_host_part[u_close + 1]) {
            return false;
        }
        s_host = s_host_part.substr(0, u_close + 1);
    } else {
        const std::size_t u_colon = s_host_part.find(':');
        s_host = (std::string::npos == u_colon) ? s_host_part : s_host_part.substr(0, u_colon);
    }
    return !s_host.empty();
}

namespace {

const std::map<std::string, std::string> ACTION_LABELS = {
    {"read", "Read the document"},
    {"annotate", "Add notes or highlights"},
    {"edit-graphics", "Edit graphics"},
    {"reorder-pages", "Rearrange pages"},
    {"rotate-pages", "Rotate pages"},
    {"split-pages", "Save selected pages"},
    {"merge-documents", "Combine documents"},
    {"extract-text", "Extract text"},
    {"extract-images", "Extract embedded images"},
    {"render-pages", "Save whole pages as images"},
    {"recognize-text", "Make scanned pages searchable"},
    {"inspect-properties", "Examine document properties"},
    {"inspect-structure", "Check document structure"},
    {"repair", "Repair a damaged document"},
    {"present", "Present slides"}};

const std::map<std::string, int> MATURITY_WEIGHT = {
    {"mature", 18}, {"stable", 14}, {"beta", 6}, {"experimental", 2}, {"legacy", 4},
    {"unknown", 8}};
const std::map<std::string, int> USEFULNESS_WEIGHT = {
    {"primary", 24}, {"general", 16}, {"specialized", 12}, {"companion", 8},
    {"fallback", 2}, {"installed", 0}};
const std::map<std::string, int> KIND_WEIGHT = {{"gui", 4}, {"cli", 1}};
const std::map<std::string, std::string> ROLE_LABELS = {
    {"view", "Viewer"},       {"edit", "Editor"},      {"play", "Player"},
    {"present", "Presenter"}, {"manage", "Manager"},   {"run", "Runner"},
    {"convert", "Converter"}, {"inspect", "Inspector"}, {"extract", "Extractor"},
    {"process", "Processor"}, {"compile", "Compiler"}, {"library", "Library"}};
const std::set<std::string> OPEN_ROLES = {"view", "edit", "play", "present", "manage"};
const std::set<std::string> AUXILIARY_ROLES = {"run", "convert", "inspect", "extract",
                                               "process", "compile"};
const std::map<std::string, std::set<std::string>> CATEGORY_PRIMARY_AUXILIARY = {
    {"ai", {"run"}}, {"executable", {"run", "inspect"}}};
const std::map<std::string, std::string> AUXILIARY_ROLE_REASONS = {
    {"run", "Runs this kind of file rather than opening it for viewing or editing"},
    {"convert", "Converts or transforms this kind of file"},
    {"inspect", "Inspects or extracts details from this kind of file"},
    {"extract", "Extracts the contents of this kind of file from the command line"},
    {"process", "Processes this kind of file from the command line"},
    {"compile", "Compiles or typesets this kind of file"}};
constexpr int CLUE_MATCH_SCORE = 140;
constexpr int AUXILIARY_MATCH_CAP = 60;
constexpr int PROJECT_CONTEXT_BONUS = 45;
const char *RELEVANT_GROUP_OPEN = "Open and edit tools";
const char *RELEVANT_GROUP_AUXILIARY = "Auxiliary tools";

const std::map<std::string, std::regex> &role_cues() {
    static const std::map<std::string, std::regex> CUES = {
        {"view", std::regex("\\b(?:view(?:s|ed|er|ers|ing)?|preview(?:s|ed|er|ers|ing)?|browse(?:s|d|ing)?)\\b", std::regex::icase)},
        {"edit", std::regex("\\b(?:edit(?:s|ed|or|ors|ing)?|annotat(?:e|es|ed|ing|ion|ions)|retouch(?:es|ed|ing)?)\\b", std::regex::icase)},
        {"play", std::regex("\\bplay(?:s|ed|er|ers|ing|back)?\\b", std::regex::icase)},
        {"present", std::regex("\\bpresent(?:s|ed|er|ers|ing)?\\b", std::regex::icase)},
        {"manage", std::regex("\\b(?:manag(?:e|es|ed|er|ers|ing|ement)|organi[sz](?:e|es|ed|er|ers|ing)|install(?:s|ed|ing)?)\\b", std::regex::icase)},
        {"run", std::regex("\\b(?:run(?:s|ning)?|ran|runner(?:s)?|execut(?:e|es|ed|ing|ion)|emulat(?:e|es|ed|ing|ion)|virtuali[sz](?:e|es|ed|ing))\\b", std::regex::icase)},
        {"convert", std::regex("\\b(?:conver(?:t(?:s|ed|ing|er|ers)?|sion|sions)|transcod(?:e|es|ed|ing|er|ers)|encod(?:e|es|ed|ing|er|ers)|decod(?:e|es|ed|ing|er|ers))\\b", std::regex::icase)},
        {"inspect", std::regex("\\b(?:inspect(?:s|ed|ing|or|ors|ion)?|analy[sz](?:e|es|ed|ing)|analysis|validat(?:e|es|ed|ing|ion)|diagnos(?:e|es|ed|ing|is))\\b", std::regex::icase)},
        {"extract", std::regex("\\b(?:extract(?:s|ed|ing|or|ors|ion)?|unpack(?:s|ed|ing)?|unzip(?:s|ped|ping)?|decompress(?:es|ed|ing|ion)?)\\b", std::regex::icase)},
        {"process", std::regex("\\b(?:process(?:es|ed|ing|ors)?|processor(?:s)?|quer(?:y|ies|ied|ying)|filter(?:s|ed|ing)?|compress(?:es|ed|ing|ion)?|remux(?:es|ed|ing)?|cop(?:y|ies|ied|ying))\\b", std::regex::icase)},
        {"compile", std::regex("\\b(?:compil(?:e|es|ed|er|ers|ing)|typeset|typesets|typesetter(?:s)?|typesetting (?:system|engine|tool))\\b", std::regex::icase)},
        {"library", std::regex("\\b(?:python|cli|command-line)\\s+library\\b|\\blibrary\\s+(?:for|to|of)\\b|\\bbindings?\\b", std::regex::icase)}};
    return CUES;
}

const std::vector<std::string> &role_order() {
    static const std::vector<std::string> ORDER = {
        "view", "edit", "play", "present", "manage", "run",
        "convert", "inspect", "extract", "process", "compile", "library"};
    return ORDER;
}

std::string require_string(const json::value_c &o_raw, const std::string &s_key,
                           const std::string &s_label) {
    const json::value_c *p_value = o_raw.member(s_key);
    if (nullptr == p_value || !p_value->is_string() ||
        util::trim(p_value->as_string()).empty()) {
        throw catalog_error_c(s_label + ": " + s_key + " must be a non-empty string");
    }
    return util::trim(p_value->as_string());
}

std::shared_ptr<catalog_application_o> parse_application(const json::value_c &o_raw,
                                                         int i_index) {
    const std::string s_label = "applications[" + std::to_string(i_index) + "]";
    if (!o_raw.is_object()) {
        throw catalog_error_c(s_label + " must be an object");
    }
    auto p_app = std::make_shared<catalog_application_o>();
    p_app->s_id = require_string(o_raw, "id", s_label);
    p_app->s_name = require_string(o_raw, "name", s_label);
    p_app->s_purpose = require_string(o_raw, "purpose", s_label);
    p_app->s_kind = o_raw.string_or("kind", "gui");
    if (KIND_WEIGHT.count(p_app->s_kind) == 0) {
        throw catalog_error_c(s_label + ": kind must be gui or cli");
    }
    p_app->s_maturity = o_raw.string_or("maturity", "unknown");
    if (MATURITY_WEIGHT.count(p_app->s_maturity) == 0) {
        throw catalog_error_c(s_label + ": unknown maturity " + p_app->s_maturity);
    }
    p_app->s_usefulness = o_raw.string_or("usefulness", "general");
    if (USEFULNESS_WEIGHT.count(p_app->s_usefulness) == 0) {
        throw catalog_error_c(s_label + ": unknown usefulness " + p_app->s_usefulness);
    }
    const json::value_c *p_usefulness_by_category = o_raw.member("usefulness_by_category");
    if (nullptr != p_usefulness_by_category) {
        if (!p_usefulness_by_category->is_object()) {
            throw catalog_error_c(s_label + ": usefulness_by_category must be an object");
        }
        for (const auto &o_pair : p_usefulness_by_category->members()) {
            if (o_pair.first.empty() || !o_pair.second.is_string() ||
                USEFULNESS_WEIGHT.count(o_pair.second.as_string()) == 0) {
                throw catalog_error_c(s_label + ": usefulness_by_category must map a category "
                                              "to a known usefulness value");
            }
            p_app->o_usefulness_by_category[o_pair.first] = o_pair.second.as_string();
        }
    }
    p_app->s_scope = o_raw.string_or("scope", "");
    if (p_app->s_scope.empty()) {
        const json::value_c *p_handles_scope = o_raw.member("handles");
        const std::size_t u_categories =
            (nullptr != p_handles_scope && nullptr != p_handles_scope->member("categories"))
                ? p_handles_scope->member("categories")->items().size()
                : 0;
        p_app->s_scope = 1 >= u_categories ? "focused" : "general";
    }
    if ("focused" != p_app->s_scope && "general" != p_app->s_scope) {
        throw catalog_error_c(s_label + ": scope must be focused or general");
    }
    const json::value_c *p_popularity = o_raw.member("popularity");
    if (nullptr == p_popularity || !p_popularity->is_number()) {
        throw catalog_error_c(s_label + ": popularity must be an integer from 0 to 100");
    }
    const double d_popularity = p_popularity->as_number();
    if (std::floor(d_popularity) != d_popularity || 0.0 > d_popularity ||
        100.0 < d_popularity) {
        throw catalog_error_c(s_label + ": popularity must be an integer from 0 to 100");
    }
    p_app->i_popularity = static_cast<int>(d_popularity);
    const json::value_c *p_handles = o_raw.member("handles");
    if (nullptr == p_handles || !p_handles->is_object() || p_handles->members().empty()) {
        throw catalog_error_c(
            s_label + ": handles must describe at least one MIME type, extension, or category");
    }
    static const std::set<std::string> HANDLE_KEYS = {"mime", "extensions", "categories",
                                                      "clues"};
    for (const auto &o_member : p_handles->members()) {
        if (HANDLE_KEYS.count(o_member.first) == 0) {
            throw catalog_error_c(s_label + ": unknown handles field " + o_member.first);
        }
    }
    bool b_has_handle = false;
    for (const char *s_key : {"mime", "extensions", "categories", "clues"}) {
        std::vector<std::string> o_values;
        const json::value_c *p_value = p_handles->member(s_key);
        if (nullptr != p_value) {
            if (!p_value->is_array()) {
                throw catalog_error_c(s_label + ": handles." + s_key +
                                      " must be a list of strings");
            }
            for (const json::value_c &o_item : p_value->items()) {
                if (!o_item.is_string() || o_item.as_string().empty()) {
                    throw catalog_error_c(s_label + ": handles." + s_key +
                                          " must be a list of strings");
                }
                o_values.push_back(o_item.as_string());
            }
        }
        if (!o_values.empty()) {
            b_has_handle = true;
        }
        p_app->o_handles[s_key] = o_values;
    }
    if (!b_has_handle) {
        throw catalog_error_c(
            s_label + ": handles must describe at least one MIME type, extension, or category");
    }
    for (const std::string &s_token : p_app->clue_patterns()) {
        const std::size_t u_colon = s_token.find(':');
        const std::string s_kind = (std::string::npos == u_colon)
                                       ? s_token
                                       : s_token.substr(0, u_colon);
        const std::string s_value =
            (std::string::npos == u_colon) ? "" : s_token.substr(u_colon + 1);
        if (std::string::npos == u_colon ||
            (s_kind != "filename" && s_kind != "shebang" && s_kind != "container" &&
             s_kind != "signature") ||
            s_value.empty()) {
            throw catalog_error_c(s_label + ": invalid clue " + s_token +
                                  "; use kind:value");
        }
    }
    const json::value_c *p_roles = o_raw.member("roles");
    if (nullptr == p_roles) {
        p_app->o_roles = ("gui" == p_app->s_kind) ? std::vector<std::string>{"view"}
                                                 : std::vector<std::string>{"run"};
    } else {
        if (!p_roles->is_array() || p_roles->items().empty()) {
            throw catalog_error_c(s_label + ": roles must be a list of known role names");
        }
        for (const json::value_c &o_role : p_roles->items()) {
            if (!o_role.is_string() || ROLE_LABELS.count(o_role.as_string()) == 0) {
                throw catalog_error_c(s_label + ": roles must be a list of known role names");
            }
            const std::string s_role = o_role.as_string();
            if (std::find(p_app->o_roles.begin(), p_app->o_roles.end(), s_role) ==
                p_app->o_roles.end()) {
                p_app->o_roles.push_back(s_role);
            }
        }
    }
    const json::value_c *p_install = o_raw.member("install");
    if (nullptr != p_install) {
        if (!p_install->is_object()) {
            throw catalog_error_c(s_label + ": install must map a method to a package or URL");
        }
        for (const auto &o_member : p_install->members()) {
            if (!o_member.second.is_string()) {
                throw catalog_error_c(
                    s_label + ": install must map a method to a package or URL");
            }
            p_app->o_install[o_member.first] = util::trim(o_member.second.as_string());
        }
    }
    const json::value_c *p_homepage = o_raw.member("homepage");
    if (nullptr != p_homepage) {
        if (!p_homepage->is_string()) {
            throw catalog_error_c(s_label + ": homepage must be a URL string");
        }
        p_app->s_homepage = util::trim(p_homepage->as_string());
    }
    const json::value_c *p_about = o_raw.member("about");
    if (nullptr != p_about) {
        if (!p_about->is_array()) {
            throw catalog_error_c(s_label + ": about must be a list of URL strings");
        }
        for (const json::value_c &o_item : p_about->items()) {
            if (!o_item.is_string()) {
                throw catalog_error_c(s_label + ": about must be a list of URL strings");
            }
            const std::string s_url = util::trim(o_item.as_string());
            if (!is_http_url(s_url)) {
                throw catalog_error_c(s_label + ": about entries must be HTTP(S) URLs");
            }
            p_app->o_about.push_back(s_url);
        }
    }
    const json::value_c *p_desktop_ids = o_raw.member("desktop_ids");
    if (nullptr != p_desktop_ids) {
        if (!p_desktop_ids->is_array()) {
            throw catalog_error_c(s_label + ": desktop_ids must be a list of strings");
        }
        for (const json::value_c &o_item : p_desktop_ids->items()) {
            if (!o_item.is_string()) {
                throw catalog_error_c(s_label + ": desktop_ids must be a list of strings");
            }
            const std::string s_id = util::trim(o_item.as_string());
            if (s_id.empty()) {
                throw catalog_error_c(s_label + ": desktop_ids must be non-empty strings");
            }
            p_app->o_desktop_ids.push_back(s_id);
        }
    }
    for (const char *s_key : {"binary", "notes"}) {
        const json::value_c *p_value = o_raw.member(s_key);
        if (nullptr != p_value && !p_value->is_string()) {
            throw catalog_error_c(s_label + ": binary and notes must be strings");
        }
    }
    p_app->s_binary = o_raw.string_or("binary", "");
    p_app->s_notes = o_raw.string_or("notes", "");
    auto o_flatpak = p_app->o_install.find("flatpak");
    if (o_flatpak != p_app->o_install.end() && !validate_flatpak_id(o_flatpak->second)) {
        throw catalog_error_c(s_label + ": invalid Flatpak application id: " + o_flatpak->second);
    }
    if (const auto *p_items = o_raw.member("capabilities")) {
        const std::string s_field = s_label + ".capabilities";
        if (!p_items->is_array()) {
            throw catalog_error_c(s_field + " must be an array");
        }
        const auto &o_types = p_app->o_handles.at("mime");
        std::set<std::pair<std::string, std::string>> o_seen;
        for (const auto &o_item : p_items->items()) {
            const std::string s_entry = s_field + "[" + std::to_string(o_seen.size()) + "]";
            capability_o o_cap{require_string(o_item, "mime", s_entry),
                               require_string(o_item, "action", s_entry),
                               require_string(o_item, "support", s_entry),
                               require_string(o_item, "evidence", s_entry),
                               require_string(o_item, "detail", s_entry)};
            if (!mime::is_valid_mime(o_cap.s_mime) || std::string::npos != o_cap.s_mime.find('*') ||
                o_types.end() == std::find(o_types.begin(), o_types.end(), o_cap.s_mime)) {
                throw catalog_error_c(s_entry + ": list the exact MIME type in handles.mime");
            }
            if (0 == ACTION_LABELS.count(o_cap.s_action)) {
                throw catalog_error_c(s_entry + ": unknown action " + o_cap.s_action);
            }
            if ("native" != o_cap.s_support && "import" != o_cap.s_support) {
                throw catalog_error_c(s_entry + ": support must be native or import");
            }
            if (!is_capability_classification(o_cap.s_evidence)) {
                throw catalog_error_c(s_entry + ": unknown evidence classification " +
                                      o_cap.s_evidence);
            }
            if (!o_seen.emplace(o_cap.s_mime, o_cap.s_action).second) {
                throw catalog_error_c(s_entry + ": duplicate action for this MIME type");
            }
            p_app->o_capabilities.push_back(o_cap);
        }
    }
    return p_app;
}

std::string name_key(const std::string &s_value) {
    const std::string s_lower = util::to_lower(s_value);
    std::string s_result;
    bool b_space = false;
    for (const char c : s_lower) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            s_result.push_back(c);
            b_space = false;
        } else if (!s_result.empty() && !b_space) {
            s_result.push_back(' ');
            b_space = true;
        }
    }
    while (!s_result.empty() && ' ' == s_result.back()) {
        s_result.pop_back();
    }
    return s_result;
}

bool application_matches_catalog(const desktop::installed_application_o &o_application,
                                 const catalog_application_o &o_catalog) {
    if (std::find(o_catalog.o_desktop_ids.begin(), o_catalog.o_desktop_ids.end(),
                  o_application.s_desktop_id) != o_catalog.o_desktop_ids.end()) {
        return true;
    }
    auto o_flatpak = o_catalog.o_install.find("flatpak");
    if (!o_application.s_flatpak_id.empty() && o_flatpak != o_catalog.o_install.end() &&
        o_application.s_flatpak_id == o_flatpak->second) {
        return true;
    }
    if (!o_catalog.s_binary.empty() && !o_application.s_executable.empty()) {
        const std::string s_executable_name = util::basename(o_application.s_executable);
        const bool b_hosted = !o_application.s_flatpak_id.empty() ||
                              "flatpak" == s_executable_name || "snap" == s_executable_name;
        if (!b_hosted && s_executable_name == o_catalog.s_binary) {
            return true;
        }
    }
    const std::string s_installed_key = name_key(o_application.s_name);
    const std::string s_catalog_key = name_key(o_catalog.s_name);
    if (s_installed_key.empty() || s_catalog_key.empty()) {
        return false;
    }
    if (s_installed_key == s_catalog_key) {
        return true;
    }
    return util::starts_with(s_installed_key, s_catalog_key + " ") ||
           util::starts_with(s_catalog_key, s_installed_key + " ");
}

std::shared_ptr<catalog_application_o> catalog_entry_for(
    const desktop::installed_application_o &o_application,
    const application_catalog_c &o_catalog) {
    std::shared_ptr<catalog_application_o> p_best;
    std::size_t u_best_length = 0;
    for (const auto &p_candidate : o_catalog.applications) {
        if (application_matches_catalog(o_application, *p_candidate)) {
            const std::size_t u_length = name_key(p_candidate->s_name).size();
            if (!p_best || u_length > u_best_length) {
                p_best = p_candidate;
                u_best_length = u_length;
            }
        }
    }
    return p_best;
}

std::string package_name(std::string s_value) {
    const std::size_t u_slash = s_value.rfind('/');
    if (std::string::npos != u_slash) {
        s_value = s_value.substr(u_slash + 1);
    }
    if (util::ends_with(s_value, ".desktop")) {
        s_value = s_value.substr(0, s_value.size() - 8);
    }
    s_value = util::replace_all(s_value, "_", "-");
    s_value = util::replace_all(s_value, ".", "-");
    std::string s_result;
    for (const char c : s_value) {
        if ('-' == c && !s_result.empty() && '-' == s_result.back()) {
            continue;
        }
        s_result.push_back(c);
    }
    while (!s_result.empty() && '-' == s_result.front()) {
        s_result.erase(s_result.begin());
    }
    while (!s_result.empty() && '-' == s_result.back()) {
        s_result.pop_back();
    }
    return s_result;
}

std::string url_quote(const std::string &s_value) {
    static const char *const s_hex = "0123456789ABCDEF";
    std::string s_result;
    for (const unsigned char c : s_value) {
        if (std::isalnum(c) || '-' == c || '_' == c || '.' == c || '~' == c || '/' == c) {
            s_result.push_back(static_cast<char>(c));
        } else {
            s_result.push_back('%');
            s_result.push_back(s_hex[(c >> 4) & 0x0f]);
            s_result.push_back(s_hex[c & 0x0f]);
        }
    }
    return s_result;
}

void add_url(std::vector<std::string> &o_urls, const std::string &s_url) {
    if (is_http_url(s_url) &&
        std::find(o_urls.begin(), o_urls.end(), s_url) == o_urls.end()) {
        o_urls.push_back(s_url);
    }
}

void add_package_pages(std::vector<std::string> &o_urls, const std::string &s_package) {
    const std::string s_quoted = url_quote(s_package);
    add_url(o_urls, "https://tracker.debian.org/pkg/" + s_quoted);
    add_url(o_urls, "https://sources.debian.org/src/" + s_quoted + "/");
    add_url(o_urls, "https://launchpad.net/ubuntu/+source/" + s_quoted);
    add_url(o_urls, "https://repology.org/project/" + s_quoted + "/versions");
}

std::string system_executable_name(const std::string &s_executable) {
    if (s_executable.empty()) {
        return "";
    }
    if (!util::path_is_absolute(s_executable)) {
        return s_executable;
    }
    for (const char *s_prefix : {"/bin/", "/usr/bin/", "/usr/local/bin/"}) {
        if (util::starts_with(s_executable, s_prefix)) {
            return util::basename(s_executable);
        }
    }
    return "";
}

std::vector<std::string> desktop_roles(const desktop::installed_application_o &o_application) {
    std::set<std::string> o_categories;
    for (const std::string &s_category : o_application.o_categories) {
        o_categories.insert(util::to_lower(s_category));
    }
    std::vector<std::string> o_roles;
    if (o_categories.count("texteditor") > 0 || o_categories.count("ide") > 0) {
        o_roles.insert(o_roles.end(), {"edit", "view"});
    } else if (o_categories.count("viewer") > 0) {
        o_roles.push_back("view");
    } else if (o_categories.count("player") > 0) {
        o_roles.push_back("play");
    } else if (o_categories.count("filemanager") > 0) {
        o_roles.insert(o_roles.end(), {"manage", "view"});
    }
    return o_roles;
}

ranked_application_o installed_application(
    const desktop::installed_application_o &o_application,
    const application_catalog_c &o_catalog, const std::string &s_identification_category,
    const std::vector<clues::clue_o> &o_clues, const std::string &s_intent = "") {
    const std::shared_ptr<catalog_application_o> p_catalog_entry =
        catalog_entry_for(o_application, o_catalog);
    ranked_application_o o_ranked;
    const std::string s_maturity =
        p_catalog_entry ? p_catalog_entry->s_maturity : "unknown";
    const std::optional<int> o_popularity =
        p_catalog_entry ? std::optional<int>(p_catalog_entry->i_popularity) : std::nullopt;
    const std::string s_usefulness = p_catalog_entry
                                         ? p_catalog_entry->usefulness_for(s_identification_category)
                                         : "installed";
    const std::string s_purpose =
        (p_catalog_entry && !p_catalog_entry->s_purpose.empty()) ? p_catalog_entry->s_purpose
                                                                : o_application.purpose();
    std::vector<std::string> o_roles =
        p_catalog_entry ? p_catalog_entry->o_roles : desktop_roles(o_application);
    double d_score = 1000.0;
    std::vector<std::string> o_reasons;
    if ("default" == o_application.s_match_kind) {
        d_score += 300;
        o_reasons.push_back("The desktop's default application");
    } else if ("exact" == o_application.s_match_kind) {
        d_score += 220;
        o_reasons.push_back("Registers " + o_application.s_match_mime);
    } else if ("added" == o_application.s_match_kind) {
        d_score += 200;
        o_reasons.push_back("Associated with " + o_application.s_match_mime +
                            " by mimeapps.list");
    } else if ("added-ancestor" == o_application.s_match_kind) {
        d_score += 100;
        o_reasons.push_back("Associated with the related type " + o_application.s_match_mime +
                            " by mimeapps.list");
    } else {
        d_score += 80;
        o_reasons.push_back("Handles the related type " + o_application.s_match_mime);
    }
    if (!o_application.b_executable_available) {
        d_score -= 250;
        o_reasons.push_back("Its launcher is present but its program was not found");
    }
    d_score += USEFULNESS_WEIGHT.at(s_usefulness);
    if (!s_intent.empty()) {
        const bool b_fits = std::find(o_roles.begin(), o_roles.end(), s_intent) != o_roles.end();
        if (b_fits) {
            d_score += 400;
            o_reasons.push_back("Fits the " + s_intent + " intent");
        } else {
            d_score -= 400;
            o_reasons.push_back("Does not fit the " + s_intent + " intent");
        }
    }
    if (p_catalog_entry) {
        for (const std::string &s_pattern : p_catalog_entry->mime_patterns()) {
            if (mime::normalize_mime(s_pattern) == o_application.s_match_mime) {
                d_score += 60;
                o_reasons.push_back("Named as a " + o_application.s_match_mime +
                                    " handler by the catalog");
                break;
            }
        }
        if (!s_identification_category.empty()) {
            for (const std::string &s_category : p_catalog_entry->categories()) {
                if (util::to_lower(s_category) == s_identification_category) {
                    d_score += 20;
                    break;
                }
            }
        }
        for (const clues::clue_o &o_clue : o_clues) {
            for (const std::string &s_pattern : p_catalog_entry->clue_patterns()) {
                if (s_pattern == o_clue.token()) {
                    d_score += 40;
                    o_reasons.push_back("Handles " +
                                        (o_clue.s_match_label.empty() ? o_clue.s_label
                                                                      : o_clue.s_match_label));
                    break;
                }
            }
        }
    }
    o_reasons.push_back("Installed on this machine");
    o_ranked.s_identifier = o_application.s_desktop_id;
    o_ranked.s_name = o_application.s_name;
    o_ranked.s_purpose = s_purpose;
    o_ranked.s_kind = "gui";
    o_ranked.s_maturity = s_maturity;
    o_ranked.o_popularity = o_popularity;
    o_ranked.s_usefulness = s_usefulness;
    o_ranked.s_scope = p_catalog_entry ? p_catalog_entry->s_scope : "general";
    o_ranked.b_installed = true;
    o_ranked.b_usable = o_application.b_executable_available;
    if (p_catalog_entry) {
        o_ranked.o_install = p_catalog_entry->o_install;
    }
    o_ranked.o_reasons = o_reasons;
    o_ranked.d_score = d_score;
    o_ranked.s_source = "installed";
    o_ranked.o_desktop = o_application;
    o_ranked.p_catalog = p_catalog_entry;
    o_ranked.s_match_kind = o_application.s_match_kind;
    o_ranked.s_match_mime = o_application.s_match_mime;
    o_ranked.o_roles = o_roles;
    return o_ranked;
}

ranked_application_o available_application(const catalog_match_o &o_match, bool b_installed,
                                           const std::optional<desktop::installed_application_o>
                                               &o_desktop,
                                           const std::string &s_category = "") {
    const catalog_application_o &o_application = *o_match.p_application;
    double d_score = 100.0 + o_match.i_match_score +
                     USEFULNESS_WEIGHT.at(o_application.usefulness_for(s_category));
    d_score += MATURITY_WEIGHT.at(o_application.s_maturity);
    d_score += o_application.i_popularity * 0.35;
    d_score += KIND_WEIGHT.at(o_application.s_kind);
    if (b_installed) {
        d_score += 700;
    }
    ranked_application_o o_ranked;
    o_ranked.o_reasons = o_match.o_reasons;
    if (b_installed) {
        o_ranked.o_reasons.push_back("Installed, but not registered as a handler for this type");
    } else {
        o_ranked.o_reasons.push_back("Not installed");
    }
    if ("cli" == o_application.s_kind) {
        o_ranked.o_reasons.push_back("A command-line tool");
    }
    o_ranked.s_identifier = o_application.s_id;
    o_ranked.s_name = o_application.s_name;
    o_ranked.s_purpose = o_application.s_purpose;
    o_ranked.s_kind = o_application.s_kind;
    o_ranked.s_maturity = o_application.s_maturity;
    o_ranked.o_popularity = o_application.i_popularity;
    o_ranked.s_usefulness = o_application.usefulness_for(s_category);
    o_ranked.s_scope = o_application.s_scope;
    o_ranked.b_installed = b_installed;
    o_ranked.b_usable = b_installed;
    o_ranked.o_install = o_application.o_install;
    o_ranked.d_score = d_score;
    o_ranked.s_source = "catalog";
    o_ranked.o_desktop = o_desktop;
    o_ranked.p_catalog = o_match.p_application;
    o_ranked.s_match_kind = "catalog";
    o_ranked.s_match_mime = "";
    o_ranked.i_match_score = o_match.i_match_score;
    o_ranked.o_roles = o_application.o_roles;
    return o_ranked;
}

bool catalog_is_installed(const catalog_application_o &o_application,
                          const desktop::application_index_c &o_installed,
                          std::optional<desktop::installed_application_o> &o_desktop) {
    for (const auto &o_entry : o_installed.entries()) {
        if (application_matches_catalog(o_entry.second, o_application)) {
            o_desktop = o_entry.second;
            return true;
        }
    }
    if (!o_application.s_binary.empty() &&
        !util::find_in_path(o_application.s_binary).empty()) {
        o_desktop.reset();
        return true;
    }
    o_desktop.reset();
    return false;
}

bool is_word_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || '_' == c;
}

bool contains_language_term(const std::string &s_haystack, const std::string &s_term) {
    const std::string s_needle = util::to_lower(s_term);
    if (s_needle.empty()) {
        return false;
    }
    std::size_t u_pos = 0;
    while (std::string::npos != (u_pos = s_haystack.find(s_needle, u_pos))) {
        const bool b_left_ok = (0 == u_pos) || !is_word_char(s_haystack[u_pos - 1]);
        const std::size_t u_end = u_pos + s_needle.size();
        const bool b_right_ok = (u_end == s_haystack.size()) || !is_word_char(s_haystack[u_end]);
        if (b_left_ok && b_right_ok) {
            return true;
        }
        ++u_pos;
    }
    return false;
}

bool application_handles_language(const catalog_application_o &o_application,
                                  const std::string &s_language) {
    if (s_language.empty()) {
        return false;
    }
    const std::set<std::string> o_language_extensions = context::extensions_for_language(s_language);
    for (const std::string &s_extension : o_application.extensions()) {
        if (o_language_extensions.count(s_extension) > 0) {
            return true;
        }
    }
    const std::string s_description = util::to_lower(o_application.s_name + " " +
                                                     o_application.s_purpose);
    for (const std::string &s_term : context::language_terms(s_language)) {
        if (contains_language_term(s_description, s_term)) {
            return true;
        }
    }
    return false;
}

bool application_fits_project_context(const catalog_application_o &o_application,
                                      const context::project_context_o &o_context) {
    if (!o_context.b_is_source_tree || o_context.s_language.empty()) {
        return false;
    }
    const std::set<std::string> o_roles(o_application.o_roles.begin(),
                                        o_application.o_roles.end());
    const bool b_handles_language =
        application_handles_language(o_application, o_context.s_language);
    if (o_roles.count("compile") > 0 && b_handles_language) {
        return true;
    }
    if (o_roles.count("edit") > 0) {
        if (b_handles_language) {
            return true;
        }
        static const std::regex LANGUAGE_AWARE(
            "\\b(?:code editor|visual studio code|ide|lsp|programming|language (?:servers?|support|modes?)|language-specific)\\b",
            std::regex::icase);
        if (std::regex_search(o_application.s_name + " " + o_application.s_purpose,
                              LANGUAGE_AWARE)) {
            return true;
        }
    }
    return false;
}

const desktop::installed_application_o *desktop_for_ranked(
    const ranked_application_o &o_application,
    const desktop::application_index_c &o_installed) {
    if (o_application.p_catalog) {
        for (const auto &o_entry : o_installed.entries()) {
            if (application_matches_catalog(o_entry.second, *o_application.p_catalog)) {
                return &o_entry.second;
            }
        }
    }
    for (const auto &o_entry : o_installed.entries()) {
        if (o_entry.second.s_desktop_id == o_application.s_identifier ||
            o_entry.second.s_desktop_id == o_application.desktop_id() ||
            util::to_lower(o_entry.second.s_name) == util::to_lower(o_application.s_name)) {
            return &o_entry.second;
        }
    }
    return nullptr;
}

std::string desktop_entry_name(const desktop::application_index_c &o_installed,
                               const std::string &s_desktop_id) {
    if (s_desktop_id.empty()) {
        return "none";
    }
    const desktop::installed_application_o *p_entry = o_installed.entry(s_desktop_id);
    return nullptr == p_entry ? s_desktop_id : p_entry->s_name;
}

}  // namespace

std::vector<std::string> catalog_application_o::mime_patterns() const {
    auto o_found = o_handles.find("mime");
    return (o_found == o_handles.end()) ? std::vector<std::string>() : o_found->second;
}
std::vector<std::string> catalog_application_o::extensions() const {
    std::vector<std::string> o_result;
    auto o_found = o_handles.find("extensions");
    if (o_found != o_handles.end()) {
        for (std::string s_extension : o_found->second) {
            s_extension = util::to_lower(s_extension);
            while (!s_extension.empty() && '.' == s_extension.front()) {
                s_extension.erase(s_extension.begin());
            }
            o_result.push_back(s_extension);
        }
    }
    return o_result;
}
std::vector<std::string> catalog_application_o::categories() const {
    auto o_found = o_handles.find("categories");
    return (o_found == o_handles.end()) ? std::vector<std::string>() : o_found->second;
}
std::vector<std::string> catalog_application_o::clue_patterns() const {
    auto o_found = o_handles.find("clues");
    return (o_found == o_handles.end()) ? std::vector<std::string>() : o_found->second;
}
std::string catalog_application_o::role_label() const {
    if (o_roles.empty()) {
        return "";
    }
    auto o_label = ROLE_LABELS.find(o_roles[0]);
    return (o_label == ROLE_LABELS.end()) ? "" : o_label->second;
}
bool catalog_application_o::is_auxiliary_for(const std::string &s_category) const {
    if (o_roles.empty()) {
        return false;
    }
    bool b_open = false;
    for (const std::string &s_role : o_roles) {
        if (OPEN_ROLES.count(s_role) > 0) {
            b_open = true;
            break;
        }
    }
    if (b_open) {
        return false;
    }
    std::set<std::string> o_auxiliary;
    for (const std::string &s_role : o_roles) {
        if (AUXILIARY_ROLES.count(s_role) > 0) {
            o_auxiliary.insert(s_role);
        }
    }
    if (o_auxiliary.empty()) {
        return false;
    }
    std::set<std::string> o_primary;
    auto o_primary_found = CATEGORY_PRIMARY_AUXILIARY.find(s_category);
    if (o_primary_found != CATEGORY_PRIMARY_AUXILIARY.end()) {
        o_primary = o_primary_found->second;
    }
    for (const std::string &s_role : o_auxiliary) {
        if (o_primary.count(s_role) == 0) {
            return true;
        }
    }
    return false;
}
std::string catalog_application_o::usefulness_for(const std::string &s_category) const {
    auto o_found = o_usefulness_by_category.find(util::to_lower(s_category));
    return o_found == o_usefulness_by_category.end() ? s_usefulness : o_found->second;
}
const std::string &capability_o::label() const {
    return ACTION_LABELS.at(s_action);
}

json::value_c capability_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("action", json::value_c::make_string(s_action));
    o_value.set_member("label", json::value_c::make_string(label()));
    o_value.set_member("support", json::value_c::make_string(s_support));
    o_value.set_member("evidence", json::value_c::make_string(s_evidence));
    o_value.set_member("detail", json::value_c::make_string(s_detail));
    return o_value;
}

json::value_c catalog_application_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    auto o_actions = json::value_c::make_array();
    for (const auto &o_cap : o_capabilities) {
        o_actions.append_item(o_cap.to_json());
    }
    o_value.set_member("capabilities", o_actions);
    o_value.set_member("id", json::value_c::make_string(s_id));
    o_value.set_member("name", json::value_c::make_string(s_name));
    o_value.set_member("purpose", json::value_c::make_string(s_purpose));
    o_value.set_member("kind", json::value_c::make_string(s_kind));
    o_value.set_member("maturity", json::value_c::make_string(s_maturity));
    o_value.set_member("popularity", json::value_c::make_int(i_popularity));
    o_value.set_member("usefulness", json::value_c::make_string(s_usefulness));
    json::value_c o_usefulness_by_category_value = json::value_c::make_object();
    for (const auto &o_pair : o_usefulness_by_category) {
        o_usefulness_by_category_value.set_member(o_pair.first,
                                                  json::value_c::make_string(o_pair.second));
    }
    o_value.set_member("usefulness_by_category", o_usefulness_by_category_value);
    o_value.set_member("scope", json::value_c::make_string(s_scope));
    json::value_c o_roles_value = json::value_c::make_array();
    for (const std::string &s_role : o_roles) {
        o_roles_value.append_item(json::value_c::make_string(s_role));
    }
    o_value.set_member("roles", o_roles_value);
    json::value_c o_handles_value = json::value_c::make_object();
    for (const char *s_key : {"mime", "extensions", "categories", "clues"}) {
        json::value_c o_array = json::value_c::make_array();
        auto o_found = o_handles.find(s_key);
        if (o_found != o_handles.end()) {
            for (const std::string &s_item : o_found->second) {
                o_array.append_item(json::value_c::make_string(s_item));
            }
        }
        o_handles_value.set_member(s_key, o_array);
    }
    o_value.set_member("handles", o_handles_value);
    json::value_c o_install_value = json::value_c::make_object();
    for (const auto &o_pair : o_install) {
        o_install_value.set_member(o_pair.first, json::value_c::make_string(o_pair.second));
    }
    o_value.set_member("install", o_install_value);
    o_value.set_member("homepage", json::value_c::make_string(s_homepage));
    json::value_c o_about_value = json::value_c::make_array();
    for (const std::string &s_url : o_about) {
        o_about_value.append_item(json::value_c::make_string(s_url));
    }
    o_value.set_member("about", o_about_value);
    json::value_c o_desktop_value = json::value_c::make_array();
    for (const std::string &s_id : o_desktop_ids) {
        o_desktop_value.append_item(json::value_c::make_string(s_id));
    }
    o_value.set_member("desktop_ids", o_desktop_value);
    o_value.set_member("binary", json::value_c::make_string(s_binary));
    o_value.set_member("notes", json::value_c::make_string(s_notes));
    return o_value;
}

json::value_c catalog_match_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("application", p_application ? p_application->to_json()
                                                    : json::value_c::make_null());
    o_value.set_member("match_score", json::value_c::make_int(i_match_score));
    json::value_c o_reasons_value = json::value_c::make_array();
    for (const std::string &s_reason : o_reasons) {
        o_reasons_value.append_item(json::value_c::make_string(s_reason));
    }
    o_value.set_member("reasons", o_reasons_value);
    return o_value;
}

std::vector<std::string> purpose_required_roles(const std::string &s_purpose) {
    std::vector<std::string> o_required;
    for (const std::string &s_role : role_order()) {
        auto o_cue = role_cues().find(s_role);
        if (o_cue == role_cues().end()) {
            continue;
        }
        std::string s_test = s_purpose;
        if ("process" == s_role) {
            s_test = std::regex_replace(
                s_test, std::regex("\\bword\\s+processors?\\b", std::regex::icase),
                "text tool");
        } else if ("manage" == s_role) {
            s_test = std::regex_replace(
                s_test, std::regex("\\bwithout\\s+install(?:s|ed|ing)?\\b",
                                   std::regex::icase),
                "without tool");
        }
        if (std::regex_search(s_test, o_cue->second)) {
            o_required.push_back(s_role);
        }
    }
    return o_required;
}

std::vector<std::string> role_consistency_errors(const catalog_application_o &o_application) {
    const std::vector<std::string> o_required = purpose_required_roles(o_application.s_purpose);
    std::vector<std::string> o_missing;
    for (const std::string &s_role : o_required) {
        if (std::find(o_application.o_roles.begin(), o_application.o_roles.end(), s_role) ==
            o_application.o_roles.end()) {
            o_missing.push_back(s_role);
        }
    }
    if (o_missing.empty()) {
        return {};
    }
    return {o_application.s_id + ": roles [" + util::join(o_application.o_roles, ", ") +
            "] are inconsistent with the purpose sentence; missing roles implied by the purpose: " +
            util::join(o_missing, ", ")};
}

bool validate_flatpak_id(const std::string &s_identifier) {
    if (std::string::npos == s_identifier.find('.')) {
        return false;
    }
    const std::vector<std::string> o_components = util::split(s_identifier, '.');
    for (std::size_t u_index = 0; u_index + 1 < o_components.size(); ++u_index) {
        const std::string &s_component = o_components[u_index];
        if (s_component.empty()) {
            return false;
        }
        for (const char c : s_component) {
            if (!(std::isalnum(static_cast<unsigned char>(c)) || '_' == c)) {
                return false;
            }
        }
    }
    const std::string &s_last = o_components.back();
    if (s_last.empty()) {
        return false;
    }
    for (const char c : s_last) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || '_' == c || '-' == c)) {
            return false;
        }
    }
    return true;
}

application_catalog_c application_catalog_c::load(const std::string &s_path) {
    std::string s_catalog_path = s_path;
    if (s_catalog_path.empty()) {
        const char *s_override = std::getenv("FILETYPE_CATALOG_FILE");
        if (nullptr != s_override && '\0' != s_override[0]) {
            s_catalog_path = s_override;
        }
    }
    std::string s_text;
    std::string s_display_path;
    bool b_ok = false;
    if (!s_catalog_path.empty()) {
        s_display_path = s_catalog_path;
        s_text = util::read_text_file(s_catalog_path, b_ok);
        if (!b_ok) {
            throw catalog_error_c("cannot read catalog " + s_catalog_path);
        }
    } else {
        s_display_path = "embedded:application-catalog.json";
        s_text = embedded_catalog_json();
    }
    json::value_c o_raw;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_raw, s_error)) {
        throw catalog_error_c("catalog " + s_display_path + " is not valid JSON: " + s_error);
    }
    return from_document(o_raw, s_display_path);
}

application_catalog_c application_catalog_c::from_document(const json::value_c &o_raw,
                                                           const std::string &s_path) {
    if (!o_raw.is_object()) {
        throw catalog_error_c("the catalog root must be an object");
    }
    const json::value_c *p_schema = o_raw.member("schema");
    if (nullptr == p_schema || !p_schema->is_number() ||
        CATALOG_SCHEMA != static_cast<int>(p_schema->as_number())) {
        throw catalog_error_c("unsupported catalog schema");
    }
    const json::value_c *p_entries = o_raw.member("applications");
    if (nullptr == p_entries || !p_entries->is_array()) {
        throw catalog_error_c("the catalog has no applications list");
    }
    application_catalog_c o_catalog;
    o_catalog.s_path = s_path;
    o_catalog.i_schema = CATALOG_SCHEMA;
    std::set<std::string> o_seen;
    int i_index = 0;
    for (const json::value_c &o_entry : p_entries->items()) {
        std::shared_ptr<catalog_application_o> p_application =
            parse_application(o_entry, i_index);
        ++i_index;
        if (o_seen.count(p_application->s_id) > 0) {
            throw catalog_error_c("duplicate application id: " + p_application->s_id);
        }
        o_seen.insert(p_application->s_id);
        o_catalog.o_by_id[p_application->s_id] = p_application;
        o_catalog.applications.push_back(p_application);
    }
    return o_catalog;
}

const std::shared_ptr<catalog_application_o> application_catalog_c::get(
    const std::string &s_identifier) const {
    auto o_found = o_by_id.find(s_identifier);
    return (o_found == o_by_id.end()) ? nullptr : o_found->second;
}

std::vector<std::shared_ptr<catalog_application_o>> application_catalog_c::search(
    const std::string &s_query) const {
    const std::string s_needle = util::to_lower(util::trim(s_query));
    if (s_needle.empty()) {
        return applications;
    }
    std::vector<std::shared_ptr<catalog_application_o>> o_results;
    for (const auto &p_application : applications) {
        std::string s_haystack = p_application->s_id + " " + p_application->s_name + " " +
                                 p_application->s_purpose + " " +
                                 util::join(p_application->mime_patterns(), " ") + " " +
                                 util::join(p_application->extensions(), " ") + " " +
                                 util::join(p_application->categories(), " ");
        if (std::string::npos != util::to_lower(s_haystack).find(s_needle)) {
            o_results.push_back(p_application);
        }
    }
    return o_results;
}

std::vector<catalog_match_o> application_catalog_c::matches(
    const std::string &s_mime, const std::string &s_extension, const std::string &s_category,
    const mime::type_index_c *p_index, bool b_installable_only,
    const std::vector<clues::clue_o> &o_clues, const std::string &s_intent) const {
    const std::string s_normalized = mime::normalize_mime(s_mime);
    std::string s_clean_extension = util::to_lower(s_extension);
    while (!s_clean_extension.empty() && '.' == s_clean_extension.front()) {
        s_clean_extension.erase(s_clean_extension.begin());
    }
    const std::string s_lower_category = util::to_lower(s_category);
    std::set<std::string> o_family = {s_normalized};
    if (nullptr != p_index) {
        const std::vector<std::string> o_family_list = p_index->handler_family(s_normalized);
        o_family = std::set<std::string>(o_family_list.begin(), o_family_list.end());
    }
    std::map<std::string, const clues::clue_o *> o_clue_by_token;
    for (const clues::clue_o &o_clue : o_clues) {
        o_clue_by_token[o_clue.token()] = &o_clue;
    }
    std::vector<catalog_match_o> o_matches;
    for (const auto &p_application : applications) {
        int i_score = 0;
        std::vector<std::string> o_reasons;
        for (const std::string &s_token : p_application->clue_patterns()) {
            auto o_clue = o_clue_by_token.find(s_token);
            if (o_clue != o_clue_by_token.end()) {
                i_score = std::max(i_score, CLUE_MATCH_SCORE);
                const clues::clue_o &o_found = *o_clue->second;
                o_reasons.push_back("Handles " +
                                    (o_found.s_match_label.empty() ? o_found.s_label
                                                                   : o_found.s_match_label));
            }
        }
        for (const std::string &s_raw_pattern : p_application->mime_patterns()) {
            const std::string s_pattern = mime::normalize_mime(s_raw_pattern);
            if (s_pattern == s_normalized) {
                i_score = std::max(i_score, 130);
                o_reasons.push_back("Handles " + s_normalized + " directly");
            } else if (util::ends_with(s_pattern, "/*") &&
                       util::starts_with(s_normalized, s_pattern.substr(0, s_pattern.size() - 1))) {
                i_score = std::max(i_score, 110);
                o_reasons.push_back("Handles the " + s_pattern.substr(0, s_pattern.size() - 1) +
                                    " family");
            } else if (o_family.count(s_pattern) > 0) {
                i_score = std::max(i_score, 90);
                o_reasons.push_back("Handles the related type " + s_pattern);
            }
        }
        if (!s_clean_extension.empty()) {
            const std::vector<std::string> o_extensions = p_application->extensions();
            if (std::find(o_extensions.begin(), o_extensions.end(), s_clean_extension) !=
                o_extensions.end()) {
                i_score = std::max(i_score, 100);
                o_reasons.push_back("Handles ." + s_clean_extension + " files");
            } else {
                for (const std::string &s_candidate : o_extensions) {
                    if (util::ends_with(s_clean_extension, "." + s_candidate) ||
                        util::ends_with(s_candidate, "." + s_clean_extension)) {
                        i_score = std::max(i_score, 95);
                        o_reasons.push_back("Handles the ." + s_candidate + " family");
                        break;
                    }
                }
            }
        }
        if (!s_lower_category.empty()) {
            for (const std::string &s_app_category : p_application->categories()) {
                if (util::to_lower(s_app_category) == s_lower_category) {
                    i_score = std::max(i_score, 45);
                    o_reasons.push_back("A " +
                                        util::to_lower(mime::category_label(s_lower_category)) +
                                        " application");
                    break;
                }
            }
        }
        if (0 == i_score) {
            continue;
        }
        if (b_installable_only && p_application->o_install.empty()) {
            continue;
        }
        if (p_application->is_auxiliary_for(s_lower_category)) {
            i_score = std::min(i_score, AUXILIARY_MATCH_CAP);
            const std::string s_role = [&]() {
                for (const std::string &s_candidate : p_application->o_roles) {
                    if (AUXILIARY_ROLES.count(s_candidate) > 0) {
                        return s_candidate;
                    }
                }
                return std::string();
            }();
            auto o_reason = AUXILIARY_ROLE_REASONS.find(s_role);
            o_reasons.insert(o_reasons.begin(),
                             o_reason == AUXILIARY_ROLE_REASONS.end()
                                 ? "An auxiliary tool for this kind of file"
                                 : o_reason->second);
        }
        if (!s_intent.empty()) {
            const bool b_fits = std::find(p_application->o_roles.begin(),
                                          p_application->o_roles.end(), s_intent) !=
                                p_application->o_roles.end();
            if (b_fits) {
                i_score += 60;
                o_reasons.push_back("Fits the " + s_intent + " intent");
            } else {
                i_score = std::max(1, i_score - 60);
                o_reasons.push_back("Does not fit the " + s_intent + " intent");
            }
        }
        catalog_match_o o_match;
        o_match.p_application = p_application;
        o_match.i_match_score = i_score;
        o_match.o_reasons = o_reasons;
        o_matches.push_back(o_match);
    }
    std::sort(o_matches.begin(), o_matches.end(),
              [&s_lower_category](const catalog_match_o &o_left,
                                  const catalog_match_o &o_right) {
                  if (o_left.i_match_score != o_right.i_match_score) {
                      return o_left.i_match_score > o_right.i_match_score;
                  }
                  if (o_left.p_application->s_scope != o_right.p_application->s_scope) {
                      return "focused" == o_left.p_application->s_scope;
                  }
                  const int i_left_use =
                      USEFULNESS_WEIGHT.at(o_left.p_application->usefulness_for(s_lower_category));
                  const int i_right_use =
                      USEFULNESS_WEIGHT.at(o_right.p_application->usefulness_for(s_lower_category));
                  if (i_left_use != i_right_use) {
                      return i_left_use > i_right_use;
                  }
                  if (o_left.p_application->i_popularity !=
                      o_right.p_application->i_popularity) {
                      return o_left.p_application->i_popularity >
                             o_right.p_application->i_popularity;
                  }
                  return util::to_lower(o_left.p_application->s_name) <
                         util::to_lower(o_right.p_application->s_name);
              });
    if (("package" == s_lower_category || "ai" == s_lower_category ||
         "wallet" == s_lower_category)) {
        bool b_has_specific = false;
        for (const catalog_match_o &o_match : o_matches) {
            if (45 < o_match.i_match_score) {
                b_has_specific = true;
                break;
            }
        }
        if (b_has_specific) {
            std::vector<catalog_match_o> o_filtered;
            for (const catalog_match_o &o_match : o_matches) {
                if (45 < o_match.i_match_score) {
                    o_filtered.push_back(o_match);
                }
            }
            o_matches = o_filtered;
        }
    }
    return o_matches;
}

json::value_c application_catalog_c::stats_json() const {
    std::set<std::string> o_mime_patterns;
    std::set<std::string> o_extensions;
    std::map<std::string, int> o_categories;
    for (const auto &p_application : applications) {
        for (const std::string &s_pattern : p_application->mime_patterns()) {
            o_mime_patterns.insert(s_pattern);
        }
        for (const std::string &s_extension : p_application->extensions()) {
            o_extensions.insert(s_extension);
        }
        for (const std::string &s_category : p_application->categories()) {
            o_categories[s_category]++;
        }
    }
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("applications", json::value_c::make_int(applications.size()));
    o_value.set_member("mime_patterns", json::value_c::make_int(o_mime_patterns.size()));
    o_value.set_member("extensions", json::value_c::make_int(o_extensions.size()));
    json::value_c o_categories_value = json::value_c::make_object();
    for (const auto &o_pair : o_categories) {
        o_categories_value.set_member(o_pair.first, json::value_c::make_int(o_pair.second));
    }
    o_value.set_member("categories", o_categories_value);
    o_value.set_member("path", json::value_c::make_string(s_path));
    return o_value;
}

int application_catalog_c::application_count() const {
    return static_cast<int>(applications.size());
}

std::vector<std::string> application_catalog_c::validate() const {
    std::vector<std::string> o_errors;
    std::map<std::string, std::string> o_seen_desktop_ids;
    for (const auto &p_application : applications) {
        for (const std::string &s_pattern : p_application->mime_patterns()) {
            if (!mime::is_valid_mime(s_pattern)) {
                o_errors.push_back(p_application->s_id + ": invalid MIME pattern " + s_pattern);
            }
        }
        auto o_extensions = p_application->o_handles.find("extensions");
        if (o_extensions != p_application->o_handles.end()) {
            for (const std::string &s_extension : o_extensions->second) {
                if (!s_extension.empty() && '.' == s_extension[0]) {
                    o_errors.push_back(p_application->s_id +
                                       ": extension should not start with a dot: " + s_extension);
                }
            }
        }
        if (!p_application->s_homepage.empty() && !is_http_url(p_application->s_homepage)) {
            o_errors.push_back(p_application->s_id +
                               ": homepage must be an HTTP(S) URL: " +
                               p_application->s_homepage);
        }
        auto o_url = p_application->o_install.find("url");
        if (o_url != p_application->o_install.end() && !o_url->second.empty() &&
            !is_http_url(o_url->second)) {
            o_errors.push_back(p_application->s_id +
                               ": install.url must be an HTTP(S) URL: " + o_url->second);
        }
        for (const std::string &s_desktop_id : p_application->o_desktop_ids) {
            auto o_owner = o_seen_desktop_ids.find(s_desktop_id);
            if (o_owner != o_seen_desktop_ids.end() && o_owner->second != p_application->s_id) {
                o_errors.push_back(p_application->s_id + ": duplicate desktop_id " +
                                   s_desktop_id + " (also in " + o_owner->second + ")");
            } else {
                o_seen_desktop_ids[s_desktop_id] = p_application->s_id;
            }
        }
        if ("focused" != p_application->s_scope && "general" != p_application->s_scope) {
            o_errors.push_back(p_application->s_id + ": scope must be focused or general");
        }
        for (const auto &o_pair : p_application->o_usefulness_by_category) {
            if (o_pair.first.empty() || USEFULNESS_WEIGHT.count(o_pair.second) == 0) {
                o_errors.push_back(p_application->s_id +
                                   ": usefulness_by_category must map a category to a known "
                                   "usefulness value");
            }
        }
        const std::vector<std::string> o_role_errors = role_consistency_errors(*p_application);
        o_errors.insert(o_errors.end(), o_role_errors.begin(), o_role_errors.end());
        static const std::set<std::string> INSTALL_METHODS = {"apt", "flatpak", "snap", "url"};
        if (p_application->o_install.empty()) {
            o_errors.push_back(p_application->s_id +
                               ": install must record at least one install hint");
        } else {
            for (const auto &o_pair : p_application->o_install) {
                if (INSTALL_METHODS.count(o_pair.first) == 0) {
                    o_errors.push_back(p_application->s_id + ": unknown install method " +
                                       o_pair.first);
                } else if (util::trim(o_pair.second).empty()) {
                    o_errors.push_back(p_application->s_id + ": install." + o_pair.first +
                                       " must not be empty");
                }
            }
        }
    }
    return o_errors;
}

std::string ranked_application_o::role_label() const {
    if (o_roles.empty()) {
        return "";
    }
    auto o_label = ROLE_LABELS.find(o_roles[0]);
    return (o_label == ROLE_LABELS.end()) ? "" : o_label->second;
}

std::string ranked_application_o::desktop_id() const {
    return o_desktop ? o_desktop->s_desktop_id : "";
}

bool ranked_application_o::terminal() const {
    return o_desktop && o_desktop->b_terminal;
}

std::vector<std::string> ranked_application_o::about_urls() const {
    return about_candidates(p_catalog, o_desktop ? &*o_desktop : nullptr);
}

std::vector<about::about_link_o> ranked_application_o::about_links() const {
    std::vector<about::about_link_o> o_links;
    for (const std::string &s_url : about_urls()) {
        about::about_link_o o_link;
        o_link.s_url = s_url;
        o_link.s_category = about::category_for_url(s_url);
        o_link.s_label = about::link_label(s_url);
        o_links.push_back(o_link);
    }
    return o_links;
}

std::string ranked_application_o::about_url() const {
    const std::vector<std::string> o_urls = about_urls();
    return o_urls.empty() ? "" : o_urls[0];
}

json::value_c ranked_application_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("id", json::value_c::make_string(s_identifier));
    o_value.set_member("name", json::value_c::make_string(s_name));
    o_value.set_member("purpose", json::value_c::make_string(s_purpose));
    o_value.set_member("kind", json::value_c::make_string(s_kind));
    o_value.set_member("maturity", json::value_c::make_string(s_maturity));
    o_value.set_member("popularity", o_popularity ? json::value_c::make_int(*o_popularity)
                                                   : json::value_c::make_null());
    o_value.set_member("usefulness", json::value_c::make_string(s_usefulness));
    o_value.set_member("scope", json::value_c::make_string(s_scope));
    json::value_c o_roles_value = json::value_c::make_array();
    for (const std::string &s_role : o_roles) {
        o_roles_value.append_item(json::value_c::make_string(s_role));
    }
    o_value.set_member("roles", o_roles_value);
    o_value.set_member("role_label", json::value_c::make_string(role_label()));
    o_value.set_member("installed", json::value_c::make_boolean(b_installed));
    o_value.set_member("usable", json::value_c::make_boolean(b_usable));
    o_value.set_member("source", json::value_c::make_string(s_source));
    o_value.set_member("desktop_id", json::value_c::make_string(desktop_id()));
    o_value.set_member("terminal", json::value_c::make_boolean(terminal()));
    const std::vector<std::string> o_urls = about_urls();
    o_value.set_member("about_url", json::value_c::make_string(o_urls.empty() ? "" : o_urls[0]));
    json::value_c o_urls_value = json::value_c::make_array();
    for (const std::string &s_url : o_urls) {
        o_urls_value.append_item(json::value_c::make_string(s_url));
    }
    o_value.set_member("about_urls", o_urls_value);
    json::value_c o_links_value = json::value_c::make_array();
    for (const about::about_link_o &o_link : about_links()) {
        o_links_value.append_item(o_link.to_json());
    }
    o_value.set_member("about_links", o_links_value);
    o_value.set_member("match_kind", json::value_c::make_string(s_match_kind));
    o_value.set_member("match_mime", json::value_c::make_string(s_match_mime));
    o_value.set_member("match_score", json::value_c::make_int(i_match_score));
    o_value.set_member("score", json::value_c::make_number(std::round(d_score * 10.0) / 10.0));
    json::value_c o_reasons_value = json::value_c::make_array();
    for (const std::string &s_reason : o_reasons) {
        o_reasons_value.append_item(json::value_c::make_string(s_reason));
    }
    o_value.set_member("reasons", o_reasons_value);
    json::value_c o_install_value = json::value_c::make_object();
    for (const auto &o_pair : o_install) {
        o_install_value.set_member(o_pair.first, json::value_c::make_string(o_pair.second));
    }
    o_value.set_member("install", o_install_value);
    o_value.set_member("notes", json::value_c::make_string(p_catalog ? p_catalog->s_notes : ""));
    return o_value;
}

std::vector<ranked_application_o> recommendation_o::all() const {
    std::vector<ranked_application_o> o_result = o_installed;
    o_result.insert(o_result.end(), o_available.begin(), o_available.end());
    return o_result;
}

action_groups_t recommendation_o::actions() const {
    action_groups_t o_groups;
    for (const auto &o_app : all()) {
        if (!o_app.p_catalog || (o_app.o_desktop && !o_app.o_desktop->b_executable_available)) {
            continue;
        }
        for (const auto &o_cap : o_app.p_catalog->o_capabilities) {
            if (o_identification.s_mime == o_cap.s_mime) {
                o_groups[o_cap.s_action].push_back({o_app, o_cap});
            }
        }
    }
    // Keep the existing recommendation order within each availability and support level.
    for (auto &o_group : o_groups) {
        auto &o_tools = o_group.second;
        std::stable_sort(
            o_tools.begin(), o_tools.end(), [](const auto &o_left, const auto &o_right) {
                if (o_left.o_application.b_installed != o_right.o_application.b_installed) {
                    return o_left.o_application.b_installed;
                }
                return "native" == o_left.o_capability.s_support &&
                       "import" == o_right.o_capability.s_support;
            });
    }
    return o_groups;
}

json::value_c recommendation_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    json::value_c o_installed_value = json::value_c::make_array();
    for (const ranked_application_o &o_application : o_installed) {
        o_installed_value.append_item(o_application.to_json());
    }
    o_value.set_member("installed", o_installed_value);
    json::value_c o_available_value = json::value_c::make_array();
    for (const ranked_application_o &o_application : o_available) {
        o_available_value.append_item(o_application.to_json());
    }
    o_value.set_member("available", o_available_value);
    o_value.set_member("default", o_default ? o_default->to_json() : json::value_c::make_null());
    o_value.set_member("unhandled", json::value_c::make_boolean(b_unhandled));
    json::value_c o_notes_value = json::value_c::make_array();
    for (const std::string &s_note : o_notes) {
        o_notes_value.append_item(json::value_c::make_string(s_note));
    }
    o_value.set_member("notes", o_notes_value);
    return o_value;
}

std::vector<std::string> about_candidates(
    const std::shared_ptr<catalog_application_o> &p_catalog_application,
    const desktop::installed_application_o *p_desktop) {
    std::vector<std::string> o_urls;
    if (p_catalog_application && !p_catalog_application->s_homepage.empty()) {
        add_url(o_urls, p_catalog_application->s_homepage);
    } else if (nullptr != p_desktop) {
        add_url(o_urls, desktop::application_homepage(*p_desktop));
    }
    if (p_catalog_application) {
        for (const std::string &s_url : p_catalog_application->o_about) {
            add_url(o_urls, s_url);
        }
        const auto &o_install = p_catalog_application->o_install;
        auto o_url = o_install.find("url");
        if (o_url != o_install.end()) {
            add_url(o_urls, o_url->second);
        }
        auto o_flatpak = o_install.find("flatpak");
        if (o_flatpak != o_install.end()) {
            add_url(o_urls, "https://flathub.org/apps/" + url_quote(o_flatpak->second));
        }
        auto o_snap = o_install.find("snap");
        if (o_snap != o_install.end()) {
            add_url(o_urls, "https://snapcraft.io/" + url_quote(o_snap->second));
        }
        auto o_apt = o_install.find("apt");
        if (o_apt != o_install.end()) {
            add_package_pages(o_urls, o_apt->second);
        }
    }
    if (nullptr != p_desktop) {
        const std::string s_executable =
            p_desktop->s_executable.empty() ? p_desktop->s_name : p_desktop->s_executable;
        if (util::starts_with(s_executable, "/snap/bin/")) {
            std::string s_snap = util::basename(s_executable);
            const std::size_t u_dot = s_snap.find('.');
            if (std::string::npos != u_dot) {
                s_snap = s_snap.substr(0, u_dot);
            }
            add_url(o_urls, "https://snapcraft.io/" + url_quote(s_snap));
        }
        if (!p_catalog_application) {
            std::vector<std::string> o_package_names;
            const std::string s_executable_name = system_executable_name(s_executable);
            if (!s_executable_name.empty() && "flatpak" != s_executable_name &&
                "snap" != s_executable_name) {
                o_package_names.push_back(s_executable_name);
                o_package_names.push_back(package_name(s_executable_name));
            }
            std::string s_desktop_stem = p_desktop->s_desktop_id;
            if (util::ends_with(s_desktop_stem, ".desktop")) {
                s_desktop_stem = s_desktop_stem.substr(0, s_desktop_stem.size() - 8);
            }
            if (!s_desktop_stem.empty() && std::string::npos == s_desktop_stem.find('.') &&
                !util::ends_with(s_executable, "/flatpak")) {
                o_package_names.push_back(package_name(p_desktop->s_desktop_id));
            }
            std::set<std::string> o_seen;
            for (const std::string &s_package : o_package_names) {
                if (!s_package.empty() && o_seen.insert(s_package).second) {
                    add_package_pages(o_urls, s_package);
                }
            }
        }
    }
    return o_urls;
}

std::vector<std::map<std::string, std::string>> install_commands(
    const catalog_application_o &o_application) {
    std::vector<std::map<std::string, std::string>> o_commands;
    auto o_apt = o_application.o_install.find("apt");
    if (o_apt != o_application.o_install.end()) {
        o_commands.push_back({{"method", "apt"},
                              {"package", o_apt->second},
                              {"command", "sudo apt install " + o_apt->second}});
    }
    auto o_flatpak = o_application.o_install.find("flatpak");
    if (o_flatpak != o_application.o_install.end()) {
        o_commands.push_back({{"method", "flatpak"},
                              {"package", o_flatpak->second},
                              {"command", "flatpak install flathub " + o_flatpak->second}});
    }
    auto o_snap = o_application.o_install.find("snap");
    if (o_snap != o_application.o_install.end()) {
        o_commands.push_back({{"method", "snap"},
                              {"package", o_snap->second},
                              {"command", "sudo snap install " + o_snap->second}});
    }
    auto o_url = o_application.o_install.find("url");
    if (o_url != o_application.o_install.end()) {
        o_commands.push_back({{"method", "download"},
                              {"package", o_url->second},
                              {"command", "Open " + o_url->second}});
    }
    return o_commands;
}

namespace {

bool flatpak_remote_in_config(const std::string &s_path, const std::string &s_remote) {
    bool b_ok = false;
    const std::string s_text = util::read_text_file(s_path, b_ok);
    if (!b_ok) {
        return false;
    }
    const std::string s_section = "[remote \"" + s_remote + "\"]";
    for (const std::string &s_raw : util::split(s_text, '\n')) {
        std::string s_line = s_raw;
        if (!s_line.empty() && '\r' == s_line.back()) {
            s_line.pop_back();
        }
        const std::string s_trimmed = util::trim(s_line);
        if (s_trimmed.empty() || '#' == s_trimmed[0] || ';' == s_trimmed[0]) {
            continue;
        }
        if (s_section == s_trimmed) {
            return true;
        }
    }
    return false;
}

bool flatpak_remote_configured(const std::string &s_remote) {
    // The install command uses --user, so only the user installation's remote
    // configuration makes remote-add redundant.
    return flatpak_remote_in_config(paths::data_home() + "/flatpak/repo/config",
                                    s_remote);
}

std::vector<std::vector<std::string>> flatpak_provider_alternatives() {
    struct provider_o {
        const char *s_program;
        std::vector<std::string> o_arguments;
    };
    const provider_o o_providers[] = {
        {"apt-get", {"install", "-y", "flatpak"}},
        {"dnf", {"install", "-y", "flatpak"}},
        {"yum", {"install", "-y", "flatpak"}},
        {"pacman", {"-S", "--noconfirm", "flatpak"}},
        {"zypper", {"--non-interactive", "install", "flatpak"}},
        {"apk", {"add", "flatpak"}}};
    const bool b_pkexec = !util::find_in_path("pkexec").empty();
    const bool b_sudo = !util::find_in_path("sudo").empty();
    if (!b_pkexec && !b_sudo) {
        return {};
    }
    std::vector<std::vector<std::string>> o_result;
    for (const provider_o &o_provider : o_providers) {
        if (util::find_in_path(o_provider.s_program).empty()) {
            continue;
        }
        std::vector<std::string> o_argv =
            b_pkexec ? std::vector<std::string>{"pkexec", o_provider.s_program}
                     : std::vector<std::string>{"sudo", "-n", o_provider.s_program};
        o_argv.insert(o_argv.end(), o_provider.o_arguments.begin(),
                      o_provider.o_arguments.end());
        o_result.push_back(o_argv);
    }
    return o_result;
}

}  // namespace

std::vector<std::string> install_argv(const std::map<std::string, std::string> &o_command) {
    auto o_method_it = o_command.find("method");
    auto o_package_it = o_command.find("package");
    if (o_package_it == o_command.end() || o_package_it->second.empty()) {
        return {};
    }
    const std::string s_method = (o_method_it == o_command.end()) ? "" : o_method_it->second;
    const std::string s_package = o_package_it->second;
    if ("flatpak" == s_method) {
        return {"flatpak", "install", "--user", "-y", "flathub", s_package};
    }
    if ("apt" == s_method || "snap" == s_method) {
        const bool b_pkexec = !util::find_in_path("pkexec").empty();
        const bool b_sudo = !util::find_in_path("sudo").empty();
        if (!b_pkexec && !b_sudo) {
            return {};
        }
        const std::string s_tool = ("apt" == s_method) ? "apt-get" : "snap";
        if (b_pkexec) {
            if ("apt" == s_method) {
                return {"pkexec", s_tool, "install", "-y", s_package};
            }
            return {"pkexec", s_tool, "install", s_package};
        }
        if ("apt" == s_method) {
            return {"sudo", "-n", s_tool, "install", "-y", s_package};
        }
        return {"sudo", "-n", s_tool, "install", s_package};
    }
    if ("download" == s_method) {
        if (util::find_in_path("xdg-open").empty()) {
            return {};
        }
        return {"xdg-open", s_package};
    }
    return {};
}

std::vector<std::vector<std::vector<std::string>>> install_argv_attempts(
    const std::map<std::string, std::string> &o_command) {
    const std::vector<std::string> o_argv = install_argv(o_command);
    if (o_argv.empty()) {
        return {};
    }
    std::vector<std::vector<std::vector<std::string>>> o_attempts;
    auto o_method = o_command.find("method");
    if (o_method != o_command.end() && "flatpak" == o_method->second) {
        if (util::find_in_path("flatpak").empty()) {
            const std::vector<std::vector<std::string>> o_providers =
                flatpak_provider_alternatives();
            if (o_providers.empty()) {
                return {};
            }
            o_attempts.push_back(o_providers);
        }
        if (!flatpak_remote_configured("flathub")) {
            o_attempts.push_back({{"flatpak", "remote-add", "--user",
                                   "--if-not-exists", "flathub",
                                   "https://flathub.org/repo/flathub.flatpakrepo"}});
        }
    }
    o_attempts.push_back({o_argv});
    return o_attempts;
}

std::vector<std::vector<std::string>> install_argv_steps(
    const std::map<std::string, std::string> &o_command) {
    const std::vector<std::vector<std::vector<std::string>>> o_attempts =
        install_argv_attempts(o_command);
    std::vector<std::vector<std::string>> o_steps;
    for (const std::vector<std::vector<std::string>> &o_alternatives : o_attempts) {
        if (!o_alternatives.empty()) {
            o_steps.push_back(o_alternatives.front());
        }
    }
    return o_steps;
}

std::optional<std::map<std::string, std::string>> preferred_install(
    const catalog_application_o &o_application) {
    const auto o_commands = install_commands(o_application);
    if (o_commands.empty()) {
        return std::nullopt;
    }
    const std::map<std::string, bool> o_available = {
        {"apt", !util::find_in_path("apt-get").empty()},
        {"flatpak", !util::find_in_path("flatpak").empty()},
        {"snap", !util::find_in_path("snap").empty()}};
    for (const char *s_method : {"apt", "flatpak", "snap"}) {
        auto o_found = o_available.find(s_method);
        if (o_found != o_available.end() && o_found->second) {
            for (const auto &o_command : o_commands) {
                auto o_command_method = o_command.find("method");
                if (o_command_method != o_command.end() &&
                    o_command_method->second == s_method) {
                    return o_command;
                }
            }
        }
    }
    return o_commands[0];
}

std::vector<std::string> install_change_summary(
    const ranked_application_o &o_application,
    const identify::identification_o *p_identification,
    const desktop::application_index_c &o_installed_before,
    const desktop::application_index_c &o_installed_after, int i_exit_code) {
    if (0 != i_exit_code) {
        return {"Installer exited with code " + std::to_string(i_exit_code) +
                "; no successful change to report."};
    }
    std::vector<std::string> o_lines;
    const desktop::installed_application_o *p_before_entry =
        desktop_for_ranked(o_application, o_installed_before);
    const bool b_was_installed = o_application.b_installed || nullptr != p_before_entry;
    const desktop::installed_application_o *p_after_entry =
        desktop_for_ranked(o_application, o_installed_after);
    const bool b_binary_present =
        o_application.p_catalog && !o_application.p_catalog->s_binary.empty() &&
        !util::find_in_path(o_application.p_catalog->s_binary).empty();
    if (nullptr != p_after_entry) {
        if (!b_was_installed) {
            o_lines.push_back("New application: " + o_application.s_name +
                              " is now installed (" + p_after_entry->s_desktop_id + ").");
        } else {
            o_lines.push_back("Application: " + o_application.s_name + " is still installed (" +
                              p_after_entry->s_desktop_id + ").");
        }
    } else if (b_binary_present) {
        if (!b_was_installed) {
            o_lines.push_back("New application: " + o_application.s_name +
                              " is now available on PATH.");
        } else {
            o_lines.push_back("Application: " + o_application.s_name +
                              " is still available on PATH.");
        }
    } else {
        o_lines.push_back("Application: " + o_application.s_name +
                          " was not found after the command; a new session or desktop database "
                          "refresh may be needed.");
    }
    if (nullptr != p_identification) {
        const std::string s_mime = p_identification->s_mime;
        bool b_registered = false;
        if (nullptr != p_after_entry) {
            std::set<std::string> o_family;
            const std::vector<std::string> o_family_list =
                o_installed_after.types().handler_family(s_mime);
            o_family.insert(o_family_list.begin(), o_family_list.end());
            o_family.insert(s_mime);
            for (const std::string &s_mime_type : p_after_entry->o_mime_types) {
                if (o_family.count(s_mime_type) > 0) {
                    b_registered = true;
                    break;
                }
            }
        }
        if (b_registered && nullptr != p_after_entry) {
            o_lines.push_back("Handler registered the new application: yes (" +
                              p_after_entry->s_desktop_id + " registers " + s_mime + ").");
        } else {
            o_lines.push_back("Handler registered the new application: no (" +
                              o_application.s_name + " does not register " + s_mime + ").");
        }
        const std::string s_before_default = o_installed_before.default_id_for(s_mime);
        const std::string s_after_default = o_installed_after.default_id_for(s_mime);
        if (s_before_default != s_after_default) {
            o_lines.push_back("Default for " + s_mime + ": changed from " +
                              desktop_entry_name(o_installed_before, s_before_default) + " to " +
                              desktop_entry_name(o_installed_after, s_after_default) + ".");
        } else {
            o_lines.push_back("Default for " + s_mime + ": unchanged (" +
                              desktop_entry_name(o_installed_after, s_after_default) + ").");
        }
    }
    o_lines.push_back("Discover Applications… handler: " +
                      std::string(util::path_is_file(paths::handler_desktop_path())
                                      ? "installed."
                                      : "not installed."));
    return o_lines;
}

bool is_auxiliary_application(const ranked_application_o &o_application,
                              const std::string &s_category) {
    std::set<std::string> o_roles(o_application.o_roles.begin(), o_application.o_roles.end());
    for (const std::string &s_role : o_roles) {
        if (OPEN_ROLES.count(s_role) > 0) {
            return false;
        }
    }
    if (o_roles.count("library") > 0) {
        return true;
    }
    if (o_application.p_catalog) {
        return o_application.p_catalog->is_auxiliary_for(s_category);
    }
    for (const std::string &s_role : o_roles) {
        if (AUXILIARY_ROLES.count(s_role) > 0) {
            return true;
        }
    }
    return false;
}

std::vector<std::pair<std::string, std::vector<ranked_application_o>>>
group_available_applications(const std::vector<ranked_application_o> &o_available,
                             const std::string &s_category) {
    std::vector<ranked_application_o> o_open;
    std::vector<ranked_application_o> o_auxiliary;
    for (const ranked_application_o &o_application : o_available) {
        if (is_auxiliary_application(o_application, s_category)) {
            o_auxiliary.push_back(o_application);
        } else {
            o_open.push_back(o_application);
        }
    }
    std::vector<std::pair<std::string, std::vector<ranked_application_o>>> o_groups;
    if (!o_open.empty()) {
        o_groups.emplace_back(RELEVANT_GROUP_OPEN, o_open);
    }
    if (!o_auxiliary.empty()) {
        o_groups.emplace_back(RELEVANT_GROUP_AUXILIARY, o_auxiliary);
    }
    return o_groups;
}

recommendation_o recommend(const identify::identification_o &o_identification,
                           const desktop::application_index_c &o_installed,
                           const application_catalog_c &o_catalog,
                           const mime::type_index_c &o_index,
                           const std::string &s_intent) {
    recommendation_o o_recommendation;
    o_recommendation.o_identification = o_identification;
    const context::project_context_o o_context =
        context::detect_project_context(o_identification.s_path);
    const std::vector<desktop::installed_application_o> o_installed_apps =
        o_installed.for_mime(o_identification.s_mime);
    std::vector<ranked_application_o> o_ranked_installed;
    std::set<std::string> o_installed_ids;
    std::set<std::string> o_installed_names;
    for (const desktop::installed_application_o &o_application : o_installed_apps) {
        o_ranked_installed.push_back(installed_application(
            o_application, o_catalog, o_identification.s_category, o_identification.o_clues,
            s_intent));
        o_installed_ids.insert(o_application.s_desktop_id);
        o_installed_names.insert(util::to_lower(o_application.s_name));
    }
    std::sort(o_ranked_installed.begin(), o_ranked_installed.end(),
              [](const ranked_application_o &o_left, const ranked_application_o &o_right) {
                  if (o_left.b_usable != o_right.b_usable) {
                      return o_left.b_usable;
                  }
                  if (o_left.d_score != o_right.d_score) {
                      return o_left.d_score > o_right.d_score;
                  }
                  return util::to_lower(o_left.s_name) < util::to_lower(o_right.s_name);
              });
    {
        std::vector<ranked_application_o> o_unique;
        std::set<std::string> o_names;
        for (const ranked_application_o &o_application : o_ranked_installed) {
            const std::string s_key = util::to_lower(o_application.s_name);
            if (o_names.insert(s_key).second) {
                o_unique.push_back(o_application);
            }
        }
        o_ranked_installed = o_unique;
    }
    std::optional<ranked_application_o> o_default_ranked;
    for (const ranked_application_o &o_application : o_ranked_installed) {
        if ("default" == o_application.s_match_kind) {
            o_default_ranked = o_application;
            break;
        }
    }
    if (!o_default_ranked) {
        const std::string s_default_id = o_installed.default_id_for(o_identification.s_mime);
        for (const ranked_application_o &o_application : o_ranked_installed) {
            if (o_application.desktop_id() == s_default_id) {
                o_default_ranked = o_application;
                break;
            }
        }
    }
    std::string s_default_note;
    if (o_default_ranked && !o_default_ranked->b_usable) {
        s_default_note = "The desktop default, " + o_default_ranked->s_name +
                         ", is registered but its program was not found.";
        o_default_ranked.reset();
    }
    const std::string s_extension = o_identification.o_extension.s_suffix;
    std::vector<catalog_match_o> o_matches = o_catalog.matches(
        o_identification.s_mime, s_extension, o_identification.s_category, &o_index, false,
        o_identification.o_clues, s_intent);
    if (o_context.b_is_source_tree && !o_context.s_language.empty()) {
        const std::string s_context_label = o_context.language_label();
        const std::string s_marker_text =
            o_context.marker_label().empty() ? "src" : o_context.marker_label();
        for (catalog_match_o &o_match : o_matches) {
            if (application_fits_project_context(*o_match.p_application, o_context)) {
                o_match.i_match_score += PROJECT_CONTEXT_BONUS;
                o_match.o_reasons.push_back("Fits the " + s_context_label +
                                            " source-tree project context (" + s_marker_text +
                                            ")");
            }
        }
    }
    std::vector<ranked_application_o> o_available;
    std::set<std::string> o_seen_available;
    for (const catalog_match_o &o_match : o_matches) {
        const catalog_application_o &o_application = *o_match.p_application;
        if (o_seen_available.count(o_application.s_id) > 0) {
            continue;
        }
        if (o_installed_names.count(util::to_lower(o_application.s_name)) > 0) {
            continue;
        }
        std::optional<desktop::installed_application_o> o_desktop;
        const bool b_is_installed = catalog_is_installed(o_application, o_installed, o_desktop);
        if (b_is_installed && o_desktop) {
            if (o_installed_ids.count(o_desktop->s_desktop_id) > 0) {
                continue;
            }
            o_installed_ids.insert(o_desktop->s_desktop_id);
            ranked_application_o o_ranked = available_application(
                o_match, true, o_desktop, o_identification.s_category);
            o_ranked.o_reasons.insert(
                o_ranked.o_reasons.begin(),
                "Installed, but not registered for this type");
            o_ranked_installed.push_back(o_ranked);
            continue;
        }
        if (!o_seen_available.insert(o_application.s_id).second) {
            continue;
        }
        ranked_application_o o_ranked = available_application(
            o_match, b_is_installed, o_desktop, o_identification.s_category);
        if (b_is_installed && !o_desktop) {
            o_ranked.b_usable = false;
            o_ranked.o_reasons.push_back("Command-line tool; run it in a terminal");
        }
        o_available.push_back(o_ranked);
    }
    std::sort(o_available.begin(), o_available.end(),
              [](const ranked_application_o &o_left, const ranked_application_o &o_right) {
                  if (o_left.i_match_score != o_right.i_match_score) {
                      return o_left.i_match_score > o_right.i_match_score;
                  }
                  if (o_left.d_score != o_right.d_score) {
                      return o_left.d_score > o_right.d_score;
                  }
                  return util::to_lower(o_left.s_name) < util::to_lower(o_right.s_name);
              });
    bool b_has_usable = false;
    for (const ranked_application_o &o_application : o_ranked_installed) {
        if (o_application.b_usable) {
            b_has_usable = true;
            break;
        }
    }
    o_recommendation.o_installed = o_ranked_installed;
    o_recommendation.o_available = o_available;
    o_recommendation.o_default = o_default_ranked;
    o_recommendation.b_unhandled = !b_has_usable;
    if (!s_default_note.empty()) {
        o_recommendation.o_notes.push_back(s_default_note);
    }
    if (o_context.b_is_source_tree) {
        const std::string s_language_part =
            o_context.s_language.empty() ? "" : " (" + o_context.s_language + ")";
        const std::string s_marker_text =
            o_context.marker_label().empty() ? "src" : o_context.marker_label();
        o_recommendation.o_notes.push_back("Project context: source tree" + s_language_part +
                                           "; markers: " + s_marker_text + ".");
    }
    if (o_recommendation.b_unhandled && o_ranked_installed.empty()) {
        o_recommendation.o_notes.push_back(
            "No application on this machine is registered for " + o_identification.s_mime + ".");
    } else if (o_recommendation.b_unhandled) {
        o_recommendation.o_notes.push_back(
            "Handlers are registered for this type, but none of their programs were found.");
    }
    if (o_identification.b_has_conflict) {
        o_recommendation.o_notes.push_back(o_identification.o_conflict.s_explanation);
    }
    return o_recommendation;
}

}  // namespace filetype::catalog
