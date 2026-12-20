#include "about/about_links.h"
#include "catalog/application_catalog.h"
#include "enrich/catalog_enrich.h"
#include "test_harness.h"
#include "util/text.h"

#include <cstdlib>
#include <unistd.h>

using namespace filetype;

int main() {
    char s_template[] = "/tmp/filetype-about-test-XXXXXX";
    char *p_path = ::mkdtemp(s_template);
    EXPECT_TRUE(nullptr != p_path);
    if (nullptr == p_path) {
        return filetype_test::finish("about-links-test");
    }
    ::setenv("HOME", (std::string(p_path) + "/home").c_str(), 1);
    ::setenv("XDG_DATA_HOME", (std::string(p_path) + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (std::string(p_path) + "/config").c_str(), 1);
    ::setenv("XDG_CACHE_HOME", (std::string(p_path) + "/cache").c_str(), 1);
    ::setenv("XDG_DATA_DIRS", (std::string(p_path) + "/xdg").c_str(), 1);
    ::setenv("XDG_CONFIG_DIRS", (std::string(p_path) + "/xdgconfig").c_str(), 1);

    EXPECT_EQ(std::string("Project"), about::category_for_url("https://xournalpp.github.io/"));
    EXPECT_EQ(std::string("Project"), about::category_for_url("https://bztsrc.gitlab.io/usbimager/"));
    EXPECT_EQ(std::string("Repository"),
              about::category_for_url("https://github.com/pbannister/gnome-filetype-integration"));
    EXPECT_EQ(std::string("Repository"),
              about::category_for_url("https://gitlab.gnome.org/GNOME/evince"));
    EXPECT_EQ(std::string("Documentation"),
              about::category_for_url("https://docs.example.org/page"));
    EXPECT_EQ(std::string("Package"),
              about::category_for_url("https://tracker.debian.org/pkg/gimp"));
    EXPECT_EQ(std::string("Store"),
              about::category_for_url("https://flathub.org/apps/org.gimp.GIMP"));
    EXPECT_EQ(std::string("example.org/path"), about::link_label("https://www.example.org/path/"));

    // Enrichment extractors.
    EXPECT_EQ(std::string("https://example.org/deb"),
              enrich::extract_debian_homepage(
                  "<a href=\"https://example.org/deb\" title=\"upstream web homepage\">homepage</a>"));
    EXPECT_EQ(std::string(""), enrich::extract_debian_homepage("<p>no homepage</p>"));
    EXPECT_EQ(std::string("https://www.gnu.org/software/emacs"),
              enrich::extract_flathub_homepage(
                  "<a href=\"https://www.gnu.org/software/emacs\" target=\"_blank\">"
                  "<span>Project Website</span></a>"));
    EXPECT_EQ(std::string("https://www.gnu.org/software/emacs"),
              enrich::extract_flathub_homepage(
                  "\"homepage\":\"https://www.gnu.org/software/emacs\""));
    EXPECT_EQ(std::string(""), enrich::extract_flathub_homepage("<p>No website</p>"));

    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    const auto p_helix = o_catalog.get("com.github.helix");
    const auto o_urls = catalog::about_candidates(p_helix, nullptr);
    std::vector<about::about_link_o> o_links;
    for (const std::string &s_url : o_urls) {
        about::about_link_o o_link;
        o_link.s_url = s_url;
        o_link.s_category = about::category_for_url(s_url);
        o_link.s_label = about::link_label(s_url);
        o_links.push_back(o_link);
    }
    const auto o_groups = about::group_links(o_links);
    std::vector<std::string> o_categories;
    for (const auto &o_group : o_groups) {
        o_categories.push_back(o_group.first);
    }
    EXPECT_EQ(std::string("Project,Repository,Documentation,Community,Package"),
              util::join(o_categories, ","));
    EXPECT_TRUE(!o_groups.empty() && !o_groups[0].second.empty() &&
                "https://helix-editor.com/" == o_groups[0].second[0].s_url);

    // History load/save/clear and missing/invalid state fallback.
    EXPECT_EQ(about::state_path(), std::string(p_path) + "/cache/gnome-filetype-integration/about-sites.json");
    EXPECT_TRUE(about::history_entries().empty());
    json::value_c o_history = json::value_c::make_object();
    o_history.set_member("version", json::value_c::make_int(1));
    json::value_c o_sites = json::value_c::make_object();
    json::value_c o_record = json::value_c::make_object();
    o_record.set_member("last_checked", json::value_c::make_string("2026-12-20"));
    o_record.set_member("checked_at", json::value_c::make_string("2026-12-20T10:00:00+0000"));
    o_record.set_member("ok", json::value_c::make_boolean(true));
    o_record.set_member("status", json::value_c::make_int(200));
    o_record.set_member("error", json::value_c::make_string(""));
    o_sites.set_member("https://example.org/", o_record);
    o_history.set_member("sites", o_sites);
    about::save_history(o_history);
    const auto o_entries = about::history_entries();
    EXPECT_EQ(1u, o_entries.size());
    if (!o_entries.empty()) {
        EXPECT_EQ(std::string("https://example.org/"), o_entries[0].string_or("url"));
        EXPECT_TRUE(o_entries[0].boolean_or("ok", false));
        EXPECT_EQ(200LL, o_entries[0].int_or("status", 0));
    }
    EXPECT_FALSE(about::probe_url("not-a-url").b_ok);
    const std::string s_invalid = about::find_first_available({"", "not-a-url"});
    EXPECT_TRUE(s_invalid.empty());
    json::value_c o_empty = json::value_c::make_object();
    o_empty.set_member("version", json::value_c::make_int(1));
    o_empty.set_member("sites", json::value_c::make_object());
    about::save_history(o_empty);
    EXPECT_TRUE(about::history_entries().empty());
    return filetype_test::finish("about-links-test");
}
