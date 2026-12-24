#pragma once

#include "util/json.h"

#include <cstddef>
#include <string>
#include <vector>

namespace filetype::inspect {

constexpr int PDF_INSPECT_DEFAULT_MAX_PAGES = 3;
constexpr std::size_t PDF_INSPECT_DEFAULT_MAX_BYTES = 8 * 1024 * 1024;

struct inspection_o {
    bool b_ok = false;
    std::string s_error;
    std::string s_path;
    std::string s_mime = "application/pdf";
    std::string s_status = "unknown";
    std::size_t u_size = 0;
    bool b_limit_reached = false;
    int i_pages = 0;
    int i_sampled_pages = 0;
    int i_max_pages = PDF_INSPECT_DEFAULT_MAX_PAGES;
    std::size_t u_max_bytes = PDF_INSPECT_DEFAULT_MAX_BYTES;
    std::string s_title;
    std::string s_author;
    std::string s_page_size;
    std::vector<int> o_rotations;
    bool b_encrypted = false;
    bool b_has_forms = false;
    int i_annotations = 0;
    int i_images = 0;
    bool b_has_embedded_images = false;
    std::string s_text_layer = "unknown";
    std::string s_text_scope = "no pages examined";
    int i_text_pages = 0;
    int i_image_pages = 0;
    std::vector<std::string> o_notes;

    json::value_c to_json() const;
};

inspection_o inspect_pdf(const std::string &s_path,
                         int i_max_pages = PDF_INSPECT_DEFAULT_MAX_PAGES,
                         std::size_t u_max_bytes = PDF_INSPECT_DEFAULT_MAX_BYTES);

}  // namespace filetype::inspect
