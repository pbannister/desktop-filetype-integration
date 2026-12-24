#pragma once

#include "catalog/application_catalog.h"
#include "util/json.h"

#include <string>
#include <vector>

namespace filetype::discovery {

struct local_component_o {
    std::string s_command;
    bool b_available = false;
    std::string s_version;
    std::string s_identity;

    json::value_c to_json() const;
};

struct local_observation_o {
    std::string s_application;
    std::string s_mime;
    std::string s_action;
    std::string s_status;
    std::string s_summary;
    std::vector<local_component_o> o_components;
    std::vector<std::string> o_missing_components;
    std::vector<std::string> o_reasons;
    std::string s_fingerprint;
    std::string s_checked_at;

    json::value_c to_json() const;
};

std::vector<std::string> required_commands(const catalog::catalog_application_o &o_application,
                                           const catalog::capability_o &o_capability,
                                           const catalog::capability_actions_c &o_actions);
local_observation_o observe_claim(const catalog::catalog_application_o &o_application,
                                  const catalog::capability_o &o_capability,
                                  const catalog::capability_actions_c &o_actions,
                                  const std::string &s_checked_at = "");
std::string default_cache_path();
json::value_c discover_capabilities(const catalog::application_catalog_c &o_catalog,
                                    const catalog::capability_actions_c &o_actions,
                                    const std::string &s_mime = "", bool b_refresh = true,
                                    const std::string &s_cache_path = "");
json::value_c capability_status(const catalog::application_catalog_c &o_catalog,
                                const catalog::capability_actions_c &o_actions,
                                const std::string &s_mime = "",
                                const std::string &s_cache_path = "");

}  // namespace filetype::discovery
