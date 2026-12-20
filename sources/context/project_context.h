#pragma once

#include <set>
#include <string>
#include <vector>

namespace filetype::context {

struct project_context_o {
    std::string s_root;
    std::vector<std::string> o_markers;
    std::string s_language;
    std::vector<std::string> o_project_languages;
    bool b_is_source_tree = false;

    std::string marker_label() const;
    std::string language_label() const;
};

std::string language_for_path(const std::string &s_path);
std::vector<std::string> language_terms(const std::string &s_language);
std::set<std::string> extensions_for_language(const std::string &s_language);
project_context_o detect_project_context(const std::string &s_path);

}  // namespace filetype::context
