#pragma once

#include "util/json.h"

#include <string>

namespace filetype::enrich {

std::string extract_debian_homepage(const std::string &s_html);
std::string extract_flathub_homepage(const std::string &s_html);
json::value_c enrich_catalog(const std::string &s_catalog_path, bool b_debian,
                             int i_workers, bool b_dry_run, const std::string &s_state_path,
                             long long i_limit);
json::value_c catalog_status(const std::string &s_catalog_path, bool b_debian,
                             const std::string &s_state_path);

}  // namespace filetype::enrich
