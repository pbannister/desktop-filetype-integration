#pragma once

#include "clues/file_clues.h"
#include "mime/mime_index.h"
#include "util/json.h"

#include <string>
#include <vector>

namespace filetype::identify {

struct magic_result_o {
    std::string s_mime;
    std::string s_encoding;
    std::string s_description;
    bool b_available = true;
    std::string s_error;

    bool known() const;
    json::value_c to_json() const;
};

struct extension_hint_o {
    std::string s_suffix;
    std::string s_mime;
    std::string s_description;
    std::vector<mime::glob_match_o> o_matches;

    bool known() const;
    json::value_c to_json() const;
};

struct conflict_o {
    std::string s_content_mime;
    std::string s_name_mime;
    std::string s_resolution;
    std::string s_explanation;

    json::value_c to_json() const;
};

struct identification_o {
    std::string s_path;
    std::string s_mime;
    std::string s_description;
    std::string s_category;
    std::string s_category_label;
    std::string s_source;
    double d_confidence = 0.0;
    magic_result_o o_magic;
    extension_hint_o o_extension;
    bool b_has_conflict = false;
    conflict_o o_conflict;
    std::vector<std::string> o_reasons;
    std::vector<clues::clue_o> o_clues;
    bool b_exists = true;
    bool b_is_directory = false;
    bool b_is_symlink = false;
    bool b_is_regular = false;
    long long i_size = 0;
    std::string s_generic_icon;

    std::string name() const;
    std::string confidence_label() const;
    json::value_c to_json() const;
};

magic_result_o magic_probe(const std::string &s_path, bool b_want_description = true);
extension_hint_o extension_hint(const std::string &s_path, const mime::type_index_c &o_index);
identification_o identify(const std::string &s_path, const mime::type_index_c &o_index,
                          bool b_want_description = true);

}  // namespace filetype::identify
