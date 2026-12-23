#pragma once

#include "util/json.h"

#include <string>

namespace filetype::enrich {

std::string extract_debian_homepage(const std::string &s_html);
std::string extract_flathub_homepage(const std::string &s_html);
struct enrich_options_c {
    int i_workers = 16;
    bool b_dry_run = false;
    std::string s_state_path;
    long long i_limit = 50;
    long long i_older_than_seconds = 7 * 86400;
};

json::value_c enrich_catalog(const std::string &s_catalog_path, bool b_debian,
                             const enrich_options_c &o_options);
json::value_c catalog_status(const std::string &s_catalog_path, bool b_debian,
                             const std::string &s_state_path);

}  // namespace filetype::enrich
