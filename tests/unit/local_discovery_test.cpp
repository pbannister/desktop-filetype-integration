#include "catalog/application_catalog.h"
#include "catalog/capability_actions.h"
#include "discovery/local_capabilities.h"
#include "test_harness.h"

#include <string>

using namespace filetype;

int main() {
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    const catalog::capability_actions_c o_actions = catalog::capability_actions_c::load();
    const auto p_poppler = o_catalog.get("poppler-utils");
    EXPECT_TRUE(nullptr != p_poppler);
    if (p_poppler && !p_poppler->o_capabilities.empty()) {
        const auto &o_capability = p_poppler->o_capabilities[0];
        const auto o_commands = discovery::required_commands(*p_poppler, o_capability, o_actions);
        EXPECT_TRUE(!o_commands.empty());
        const discovery::local_observation_o o_observation =
            discovery::observe_claim(*p_poppler, o_capability, o_actions);
        EXPECT_TRUE("available" == o_observation.s_status ||
                    "unavailable" == o_observation.s_status ||
                    "unknown" == o_observation.s_status);
        EXPECT_TRUE(!o_observation.s_fingerprint.empty());
        EXPECT_TRUE(o_observation.to_json().is_object());
    }
    const auto o_report =
        discovery::discover_capabilities(o_catalog, o_actions, "application/pdf", false);
    EXPECT_TRUE(o_report.member("observations") != nullptr);
    return filetype_test::finish("local-discovery-test");
}
