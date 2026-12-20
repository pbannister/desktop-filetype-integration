#include "context/project_context.h"

#include "util/text.h"

#include <algorithm>
#include <map>
#include <unistd.h>

namespace filetype::context {

namespace {

const std::vector<std::pair<std::string, std::string>> PROJECT_MARKERS = {
    {".git", "git"},           {"pyproject.toml", "python"}, {"setup.py", "python"},
    {"setup.cfg", "python"},   {"requirements.txt", "python"}, {"Pipfile", "python"},
    {"package.json", "javascript"}, {"tsconfig.json", "typescript"}, {"Cargo.toml", "rust"},
    {"CMakeLists.txt", "cpp"}, {"meson.build", "cpp"}, {"go.mod", "go"},
    {"pom.xml", "java"},       {"build.gradle", "java"},     {"Gemfile", "ruby"},
    {"composer.json", "php"},  {"Package.swift", "swift"},   {"build.zig", "zig"}};

const std::map<std::string, std::string> EXTENSION_LANGUAGES = {
    {"py", "python"},    {"pyw", "python"},   {"pyi", "python"},   {"ipynb", "jupyter"},
    {"js", "javascript"}, {"mjs", "javascript"}, {"cjs", "javascript"}, {"jsx", "javascript"},
    {"ts", "typescript"}, {"tsx", "typescript"}, {"rs", "rust"},  {"c", "c"},
    {"h", "c"},          {"cc", "cpp"},       {"cpp", "cpp"},     {"cxx", "cpp"},
    {"hpp", "cpp"},      {"hh", "cpp"},       {"hxx", "cpp"},     {"cmake", "cpp"},
    {"java", "java"},    {"go", "go"},        {"rb", "ruby"},     {"php", "php"},
    {"sh", "shell"},     {"bash", "shell"},   {"zsh", "shell"},   {"lua", "lua"},
    {"tex", "latex"},    {"latex", "latex"},  {"ltx", "latex"},   {"bib", "latex"},
    {"typ", "typst"},    {"r", "r"},          {"jl", "julia"},    {"sql", "sql"}};

const std::map<std::string, std::vector<std::string>> LANGUAGE_ALIASES = {
    {"latex", {"latex", "tex"}},
    {"typescript", {"typescript", "javascript"}},
    {"cpp", {"cpp", "c++", "cmake"}}};

const int MAX_PARENT_DIRECTORIES = 16;

}  // namespace

std::string project_context_o::marker_label() const {
    return util::join(o_markers, ", ");
}

std::string project_context_o::language_label() const {
    return s_language.empty() ? "source" : s_language;
}

std::string language_for_path(const std::string &s_path) {
    const std::string s_extension = util::extension_lower(s_path);
    auto o_language = EXTENSION_LANGUAGES.find(s_extension);
    return (o_language == EXTENSION_LANGUAGES.end()) ? "" : o_language->second;
}

std::vector<std::string> language_terms(const std::string &s_language) {
    if (s_language.empty()) {
        return {};
    }
    auto o_terms = LANGUAGE_ALIASES.find(s_language);
    if (o_terms != LANGUAGE_ALIASES.end()) {
        return o_terms->second;
    }
    return {s_language};
}

std::set<std::string> extensions_for_language(const std::string &s_language) {
    std::set<std::string> o_extensions;
    for (const auto &o_pair : EXTENSION_LANGUAGES) {
        if (o_pair.second == s_language) {
            o_extensions.insert(o_pair.first);
        }
    }
    return o_extensions;
}

project_context_o detect_project_context(const std::string &s_path) {
    project_context_o o_context;
    const std::string s_target = util::expand_user(s_path);
    std::string s_absolute;
    char s_buffer[4096];
    if (nullptr != ::realpath(s_target.c_str(), s_buffer)) {
        s_absolute = s_buffer;
    } else {
        if (!util::path_is_absolute(s_target)) {
            char s_cwd[4096];
            if (nullptr != ::getcwd(s_cwd, sizeof(s_cwd))) {
                s_absolute = std::string(s_cwd) + "/" + s_target;
            } else {
                s_absolute = s_target;
            }
        } else {
            s_absolute = s_target;
        }
        s_absolute = util::path_normalize(s_absolute);
    }
    if (!util::path_exists(s_absolute)) {
        return o_context;
    }
    std::string s_directory =
        util::path_is_dir(s_absolute) ? s_absolute : util::dirname(s_absolute);
    std::string s_root;
    std::vector<std::string> o_marker_languages;
    bool b_source_directory = false;
    std::string s_current = s_directory;
    for (int i_depth = 0; i_depth < MAX_PARENT_DIRECTORIES; ++i_depth) {
        for (const auto &o_marker : PROJECT_MARKERS) {
            if (!util::path_exists(s_current + "/" + o_marker.first)) {
                continue;
            }
            if (std::find(o_context.o_markers.begin(), o_context.o_markers.end(),
                          o_marker.first) == o_context.o_markers.end()) {
                o_context.o_markers.push_back(o_marker.first);
            }
            if (s_root.empty()) {
                s_root = s_current;
            }
            if (!o_marker.second.empty() &&
                std::find(o_marker_languages.begin(), o_marker_languages.end(),
                          o_marker.second) == o_marker_languages.end()) {
                o_marker_languages.push_back(o_marker.second);
            }
        }
        if ("src" == util::basename(s_current)) {
            b_source_directory = true;
            if (std::find(o_context.o_markers.begin(), o_context.o_markers.end(), "src") ==
                o_context.o_markers.end()) {
                o_context.o_markers.push_back("src");
            }
        }
        const std::string s_parent = util::dirname(s_current);
        if (s_parent == s_current) {
            break;
        }
        s_current = s_parent;
    }
    o_context.s_root = s_root;
    o_context.o_project_languages = o_marker_languages;
    o_context.s_language = language_for_path(s_absolute);
    o_context.b_is_source_tree = !o_context.o_markers.empty() || b_source_directory;
    return o_context;
}

}  // namespace filetype::context
