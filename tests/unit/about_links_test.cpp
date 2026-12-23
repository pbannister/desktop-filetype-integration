#include "about/about_links.h"
#include "catalog/application_catalog.h"
#include "enrich/catalog_enrich.h"
#include "test_harness.h"
#include "util/text.h"

#include <cstdlib>
#include <ctime>
#include <unistd.h>

using namespace filetype;

int main() {
    const std::string s_base = filetype_test::make_temp_directory("about");
    EXPECT_TRUE(!s_base.empty());
    if (s_base.empty()) {
        return filetype_test::finish("about-links-test");
    }
    const char *p_path = s_base.c_str();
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
    EXPECT_EQ(std::string("Reference"),
              about::category_for_url("https://en.wikipedia.org/wiki/Foo"));
    EXPECT_EQ(std::string("Community"),
              about::category_for_url("https://forum.example.org/topic"));
    EXPECT_EQ(std::string("Documentation"),
              about::category_for_url("https://project.readthedocs.io/en/latest/"));
    EXPECT_EQ(std::string("Project"), about::category_for_url("https://notgithub.com/foo"));
    EXPECT_EQ(std::string("Project"), about::category_for_url("https://evilgithub.com/foo"));
    EXPECT_EQ(std::string("Project"),
              about::category_for_url("https://github.com.evil.example/foo"));
    EXPECT_EQ(std::string("Project"),
              about::category_for_url("https://gitlab.com.evil.example/foo"));
    EXPECT_EQ(std::string("Project"), about::category_for_url("https://notwikipedia.org/foo"));
    EXPECT_EQ(std::string("Project"),
              about::category_for_url("https://tracker.debian.org.evil.example/foo"));
    EXPECT_EQ(std::string("example.org/path"), about::link_label("https://www.example.org/path/"));
    EXPECT_EQ(std::string("Package"),
              about::category_for_url("https://tracker.debian.org?pkg=gimp"));
    EXPECT_EQ(std::string("Repository"),
              about::category_for_url("https://github.com#readme"));
    EXPECT_EQ(std::string("example.org"), about::link_label("https://www.example.org?x=1"));
    EXPECT_EQ(std::string("[::1]/path"), about::link_label("http://[::1]:8080/path/"));
    EXPECT_EQ(std::string("[::1]"), about::link_label("http://[::1]:8080"));
    EXPECT_EQ(std::string("example.org/path"),
              about::link_label("https://www.example.org/path/?x=1#top"));
    EXPECT_EQ(std::string("example.org"), about::link_label("https://www.example.org/?x=1"));
    EXPECT_EQ(std::string("Repository"),
              about::category_for_url("https://github.com./pbannister/x"));
    EXPECT_EQ(std::string("example.org/path"),
              about::link_label("https://www.example.org./path"));
    EXPECT_EQ(std::string("http://[::1"), about::link_label("http://[::1"));
    EXPECT_EQ(std::string("http://[::1]x"), about::link_label("http://[::1]x"));

    // Enrichment extractors.
    EXPECT_EQ(std::string("https://example.org/deb"),
              enrich::extract_debian_homepage(
                  "<a href=\"https://example.org/deb\" title=\"upstream web homepage\">homepage</a>"));
    EXPECT_EQ(std::string("https://example.org/deb-single"),
              enrich::extract_debian_homepage(
                  "<a href='https://example.org/deb-single' "
                  "title='upstream web homepage'>homepage</a>"));
    EXPECT_EQ(std::string("https://example.org/deb-reversed"),
              enrich::extract_debian_homepage(
                  "<a title=\"upstream web homepage\" "
                  "href=\"https://example.org/deb-reversed\">homepage</a>"));
    EXPECT_EQ(std::string(""), enrich::extract_debian_homepage("<p>no homepage</p>"));
    EXPECT_EQ(std::string("https://www.gnu.org/software/emacs"),
              enrich::extract_flathub_homepage(
                  "<a href=\"https://www.gnu.org/software/emacs\" target=\"_blank\">"
                  "<span>Project Website</span></a>"));
    EXPECT_EQ(std::string("https://www.gnu.org/software/emacs"),
              enrich::extract_flathub_homepage(
                  "<a href='https://www.gnu.org/software/emacs' target='_blank'>"
                  "<span>Project Website</span></a>"));
    EXPECT_EQ(std::string("https://www.gnu.org/software/emacs"),
              enrich::extract_flathub_homepage(
                  "\"homepage\":\"https://www.gnu.org/software/emacs\""));
    EXPECT_EQ(std::string(""), enrich::extract_flathub_homepage("<p>No website</p>"));
    EXPECT_EQ(std::string("https://www.gimp.org/"),
              enrich::extract_flathub_homepage(
                  R"(\"urls\":{\"homepage\":\"https://www.gimp.org/\",\"help\":\"https://x.example\"})"));
    EXPECT_EQ(std::string("https://example.org/a"),
              enrich::extract_flathub_homepage(R"("homepage":"https:\/\/example.org\/a")"));
    EXPECT_EQ(std::string("https://example.org/?a=1&b=2"),
              enrich::extract_flathub_homepage(
                  R"(\"homepage\":\"https://example.org/?a=1\u0026b=2\")"));
    EXPECT_EQ(std::string("https://example.org/?a=1&b=2"),
              enrich::extract_flathub_homepage(
                  "<a href=\"https://example.org/?a=1&amp;b=2\">Project Website</a>"));
    EXPECT_EQ(std::string("https://example.org/?a=1&b=2"),
              enrich::extract_debian_homepage(
                  "<a href=\"https://example.org/?a=1&amp;b=2\" "
                  "title=\"upstream web homepage\">homepage</a>"));
    EXPECT_EQ(std::string(""), enrich::extract_flathub_homepage("\"homepage\":\"https:///path\""));
    EXPECT_EQ(std::string(""),
              enrich::extract_flathub_homepage("\"homepage\":\"https://example.org/a b\""));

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
    about::about_link_o o_unknown_link;
    o_unknown_link.s_url = "https://example.org/custom";
    o_unknown_link.s_category = "Custom";
    o_unknown_link.s_label = "example.org/custom";
    const auto o_unknown_groups =
        about::group_links(std::vector<about::about_link_o>{o_unknown_link});
    EXPECT_TRUE(1u == o_unknown_groups.size() && "Custom" == o_unknown_groups[0].first);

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
    EXPECT_FALSE(about::probe_url("http://example.org/bad path").b_ok);
    EXPECT_FALSE(about::probe_url("http://example.org/bad\npath").b_ok);
    const about::probe_result_o o_bad_bracket =
        about::probe_url("http://[::1", 1.0, false);
    EXPECT_FALSE(o_bad_bracket.b_ok);
    EXPECT_EQ(std::string("not an HTTP(S) URL"), o_bad_bracket.s_error);
    EXPECT_EQ(1u, about::history_entries().size());
    const std::string s_invalid = about::find_first_available({"", "not-a-url"});
    EXPECT_TRUE(s_invalid.empty());

    // A cached today visit is served without probing, and an invalid URL is
    // not recorded as a visit.
    const std::time_t o_now = std::time(nullptr);
    struct tm o_local;
    ::localtime_r(&o_now, &o_local);
    char s_today[32];
    std::strftime(s_today, sizeof(s_today), "%Y-%m-%d", &o_local);
    json::value_c o_cached_history = json::value_c::make_object();
    o_cached_history.set_member("version", json::value_c::make_int(1));
    json::value_c o_cached_record = json::value_c::make_object();
    o_cached_record.set_member("last_checked", json::value_c::make_string(s_today));
    o_cached_record.set_member("checked_at", json::value_c::make_string("2026-12-20T10:00:00+0000"));
    o_cached_record.set_member("ok", json::value_c::make_boolean(true));
    o_cached_record.set_member("status", json::value_c::make_int(200));
    o_cached_record.set_member("error", json::value_c::make_string(""));
    json::value_c o_cached_sites = json::value_c::make_object();
    o_cached_sites.set_member("https://cached.example/", o_cached_record);
    o_cached_history.set_member("sites", o_cached_sites);
    about::save_history(o_cached_history);
    const about::probe_result_o o_cached =
        about::probe_url("https://cached.example/", 1.0, true);
    EXPECT_TRUE(o_cached.b_ok);
    EXPECT_EQ(200, o_cached.i_status);
    EXPECT_TRUE(o_cached.b_from_cache);
    EXPECT_TRUE(o_cached.b_checked_today);
    const about::probe_result_o o_invalid_cached =
        about::probe_url("not-a-url", 1.0, true);
    EXPECT_FALSE(o_invalid_cached.b_ok);
    EXPECT_EQ(1u, about::history_entries().size());
    int i_callbacks = 0;
    const auto o_checked = about::check_about_urls(
        {"not-a-url"}, 1.0, [&i_callbacks](const about::probe_result_o &o_result) {
            ++i_callbacks;
            EXPECT_FALSE(o_result.b_ok);
        });
    EXPECT_EQ(1u, o_checked.size());
    EXPECT_EQ(1, i_callbacks);
    EXPECT_EQ(1u, about::history_entries().size());

    json::value_c o_empty = json::value_c::make_object();
    o_empty.set_member("version", json::value_c::make_int(1));
    o_empty.set_member("sites", json::value_c::make_object());
    EXPECT_TRUE(about::save_history(o_empty));
    EXPECT_TRUE(about::history_entries().empty());

    // A sub-second probe timeout is clamped to one second for curl.
    const std::string s_fakebin = s_base + "/fakebin";
    const std::string s_curl_args = s_base + "/curl-args.txt";
    util::write_text_atomic(
        s_fakebin + "/curl",
        "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$FILETYPE_FAKE_CURL_LOG\"\nprintf '200'\n",
        0755);
    ::setenv("FILETYPE_FAKE_CURL_LOG", s_curl_args.c_str(), 1);
    const char *p_old_path = std::getenv("PATH");
    const std::string s_old_path = (nullptr == p_old_path) ? "" : p_old_path;
    ::setenv("PATH", s_fakebin.c_str(), 1);
    const about::probe_result_o o_probe =
        about::probe_url("https://example.test/timeout", 0.5, false);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_TRUE(o_probe.b_ok);
    const std::vector<std::string> o_curl_lines = util::read_lines(s_curl_args);
    bool b_timeout_one = false;
    for (std::size_t u_index = 0; u_index + 1 < o_curl_lines.size(); ++u_index) {
        if ("--max-time" == o_curl_lines[u_index] && "1" == o_curl_lines[u_index + 1]) {
            b_timeout_one = true;
        }
    }
    EXPECT_TRUE(b_timeout_one);

    const std::string s_emptybin = s_base + "/emptybin";
    util::write_text_atomic(s_emptybin + "/.keep", "");
    ::setenv("PATH", s_emptybin.c_str(), 1);
    const about::probe_result_o o_no_curl =
        about::probe_url("https://example.test/nocurl", 1.0, false);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_FALSE(o_no_curl.b_ok);
    EXPECT_CONTAINS(o_no_curl.s_error, "curl is not available");

    util::write_text_atomic(s_base + "/cache-file", "not a directory\n");
    const std::string s_dup_log = s_base + "/dup-calls.txt";
    util::write_text_atomic(
        s_fakebin + "/curl",
        "#!/bin/sh\necho call >> \"$FILETYPE_FAKE_CURL_LOG\"\nprintf '500'\n", 0755);
    util::write_text_atomic(s_dup_log, "");
    ::setenv("FILETYPE_FAKE_CURL_LOG", s_dup_log.c_str(), 1);
    ::setenv("PATH", s_fakebin.c_str(), 1);
    ::setenv("XDG_CACHE_HOME", (s_base + "/cache-file").c_str(), 1);
    const std::string s_dup_url = about::find_first_available(
        {"https://example.test/dup", "https://example.test/dup"}, 1.0);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_TRUE(s_dup_url.empty());
    EXPECT_EQ(1u, util::read_lines(s_dup_log).size());
    const std::string s_transport_log = s_base + "/transport-calls.txt";
    util::write_text_atomic(
        s_fakebin + "/curl",
        "#!/bin/sh\necho call >> \"$FILETYPE_FAKE_CURL_LOG\"\n"
        "echo 'network failure' >&2\nexit 7\n",
        0755);
    util::write_text_atomic(s_transport_log, "");
    ::setenv("FILETYPE_FAKE_CURL_LOG", s_transport_log.c_str(), 1);
    ::setenv("PATH", s_fakebin.c_str(), 1);
    const about::probe_result_o o_transport =
        about::probe_url("https://example.test/transport", 1.0, false);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_FALSE(o_transport.b_ok);
    EXPECT_CONTAINS(o_transport.s_error, "network failure");
    EXPECT_EQ(1u, util::read_lines(s_transport_log).size());
    util::write_text_atomic(s_fakebin + "/curl", "#!/bin/sh\nexit 7\n", 0755);
    ::setenv("PATH", s_fakebin.c_str(), 1);
    const about::probe_result_o o_exit =
        about::probe_url("https://example.test/exit", 1.0, false);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_FALSE(o_exit.b_ok);
    EXPECT_CONTAINS(o_exit.s_error, "curl exited 7");
    util::write_text_atomic(
        s_fakebin + "/curl",
        "#!/bin/sh\necho 'warning' >&2\nprintf '200'\n", 0755);
    ::setenv("PATH", s_fakebin.c_str(), 1);
    const about::probe_result_o o_warning =
        about::probe_url("https://example.test/warning", 1.0, false);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_TRUE(o_warning.b_ok);
    EXPECT_EQ(200, o_warning.i_status);
    ::setenv("XDG_CACHE_HOME", (s_base + "/cache").c_str(), 1);
    ::setenv("XDG_CACHE_HOME", (s_base + "/cache-file").c_str(), 1);
    EXPECT_FALSE(about::save_history(o_empty));
    ::setenv("XDG_CACHE_HOME", (s_base + "/cache").c_str(), 1);
    const std::string s_openbin = s_base + "/openbin";
    util::write_text_atomic(s_openbin + "/xdg-open", "#!/nonexistent\n", 0755);
    util::write_text_atomic(s_openbin + "/gio", "#!/bin/sh\nexit 0\n", 0755);
    ::setenv("PATH", s_openbin.c_str(), 1);
    EXPECT_TRUE(about::open_uri("https://example.test/open"));
    const std::string s_empty_openbin = s_base + "/empty-openbin";
    util::write_text_atomic(s_empty_openbin + "/.keep", "");
    ::setenv("PATH", s_empty_openbin.c_str(), 1);
    EXPECT_FALSE(about::open_uri("https://example.test/no-opener"));
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    return filetype_test::finish("about-links-test");
}
