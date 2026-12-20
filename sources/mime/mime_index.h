#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace filetype::mime {

constexpr const char *ICON_DIRECTORY_PLACEHOLDER = "";

std::string normalize_mime(const std::string &s_value);
bool is_valid_mime(const std::string &s_value);
std::string humanize_mime(const std::string &s_mime);
std::string category_of(const std::string &s_mime);
std::string category_generic_icon(const std::string &s_category);
std::string category_label(const std::string &s_category);
bool is_generic_mime(const std::string &s_mime);

struct glob_rule_o {
    std::string s_pattern;
    std::string s_mime;
    int i_weight = 50;
    bool b_case_sensitive = false;
    std::string s_source;
};

struct glob_match_o {
    std::string s_mime;
    std::string s_pattern;
    int i_weight = 50;
    int i_specificity = 0;
    std::string s_extension;
    std::string s_description;

    double confidence() const;
};

struct mime_type_info_o {
    std::string s_name;
    std::string s_description;
    std::vector<glob_rule_o> o_globs;
    std::vector<std::string> o_aliases;
    std::vector<std::string> o_parents;
    std::string s_icon;
    std::string s_generic_icon;
    std::string s_source;
};

class type_index_c {
public:
    static type_index_c load();
    static type_index_c load_from(const std::vector<std::string> &o_data_dirs,
                                  const std::vector<std::string> &o_mime_types_files);

    std::string canonical(const std::string &s_mime) const;
    std::vector<std::string> aliases_for(const std::string &s_mime) const;
    std::vector<std::string> ancestors(const std::string &s_mime) const;
    std::vector<std::string> family(const std::string &s_mime) const;
    std::vector<std::string> handler_family(const std::string &s_mime) const;
    std::string description(const std::string &s_mime) const;
    std::string icon(const std::string &s_mime) const;
    std::string generic_icon(const std::string &s_mime) const;
    std::vector<glob_match_o> lookup_extension(const std::string &s_filename) const;
    bool lookup_extension_name(const std::string &s_extension, glob_match_o &o_match) const;
    std::vector<std::string> extensions_for(const std::string &s_mime) const;
    std::string category(const std::string &s_mime) const;
    std::size_t type_count() const;
    std::size_t extension_count() const;

    const std::map<std::string, mime_type_info_o> &types() const;
    const std::map<std::string, std::string> &aliases() const;
    const std::map<std::string, std::vector<std::string>> &extension_map() const;
    const std::vector<glob_rule_o> &globs() const;
    const std::vector<std::string> &source_files() const;

    // For tests that construct an index by hand.
    void test_set_aliases(const std::map<std::string, std::string> &o_aliases);

private:
    void load_globs(const std::vector<std::string> &o_directories);
    void load_aliases(const std::vector<std::string> &o_directories);
    void load_subclasses(const std::vector<std::string> &o_directories);
    void load_packages(const std::vector<std::string> &o_directories);
    void load_mime_types(const std::vector<std::string> &o_files);
    void load_web_templates();
    void load_ai_models();
    void finalize();
    mime_type_info_o &add_type(const std::string &s_mime);
    void add_glob(const glob_rule_o &o_rule);
    void record_source(const std::string &s_path);
    glob_rule_o parse_glob_line(const std::string &s_line, const std::string &s_path,
                                bool &b_valid) const;
    std::vector<glob_rule_o> o_globs_;
    std::set<std::pair<std::string, std::string>> o_glob_keys_;
    std::set<std::string> o_glob_patterns_;
    std::map<std::string, mime_type_info_o> o_types_;
    std::map<std::string, std::string> o_aliases_;
    std::map<std::string, std::vector<std::string>> o_parents_;
    std::map<std::string, std::vector<std::string>> o_extension_map_;
    std::vector<std::string> o_source_files_;
    mutable std::map<std::string, std::vector<glob_match_o>> o_glob_cache_;
};

bool glob_rule_matches(const glob_rule_o &o_rule, const std::string &s_basename);

}  // namespace filetype::mime
