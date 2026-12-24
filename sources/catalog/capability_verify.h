#pragma once

#include "catalog/application_catalog.h"
#include "catalog/capability_actions.h"
#include "util/json.h"

#include <string>

namespace filetype::catalog {

json::value_c verify_pdf_capabilities(const application_catalog_c &o_catalog,
                                      const capability_actions_c &o_actions,
                                      const std::string &s_fixtures_dir = "",
                                      const std::string &s_expectations_dir = "",
                                      const std::string &s_results_file = "");

}  // namespace filetype::catalog
