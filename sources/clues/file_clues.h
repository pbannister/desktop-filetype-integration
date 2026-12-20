#pragma once

#include "util/json.h"

#include <string>
#include <vector>

namespace filetype::clues {

struct clue_o {
    std::string s_kind;
    std::string s_value;
    std::string s_label;
    std::string s_description;
    std::string s_match_label;
    std::string s_mime;
    double d_confidence = 0.0;

    std::string token() const;
    json::value_c to_json() const;
};

std::vector<clue_o> collect_clues(const std::string &s_path, const std::string &s_magic_mime,
                                  const std::string &s_extension_mime = "");

}  // namespace filetype::clues
