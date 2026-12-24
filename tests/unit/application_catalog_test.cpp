#include "catalog/application_catalog.h"
#include "test_harness.h"
#include "util/text.h"

#include <cstdlib>
#include <set>

using namespace filetype;

namespace {

catalog::application_catalog_c parse_catalog(const std::string &s_text) {
    json::value_c o_raw;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_raw, s_error)) {
        throw catalog::catalog_error_c("bad test JSON: " + s_error);
    }
    return catalog::application_catalog_c::from_document(o_raw, "test");
}

bool has_name(const std::vector<catalog::ranked_application_o> &o_apps,
              const std::string &s_name) {
    for (const auto &o_app : o_apps) {
        if (o_app.s_name == s_name) {
            return true;
        }
    }
    return false;
}

const catalog::ranked_application_o *find_name(
    const std::vector<catalog::ranked_application_o> &o_apps, const std::string &s_name) {
    for (const auto &o_app : o_apps) {
        if (o_app.s_name == s_name) {
            return &o_app;
        }
    }
    return nullptr;
}

}  // namespace

int main() {
    catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    EXPECT_TRUE(o_catalog.application_count() >= 150);
    EXPECT_TRUE(o_catalog.validate().empty());
    auto p_gimp = o_catalog.get("org.gimp.GIMP");
    EXPECT_TRUE(nullptr != p_gimp);
    const auto o_commands = catalog::install_commands(*p_gimp);
    bool b_apt = false;
    bool b_flatpak = false;
    for (const auto &o_command : o_commands) {
        if ("apt" == o_command.at("method") && std::string::npos != o_command.at("command").find("gimp")) {
            b_apt = true;
            const auto o_argv = catalog::install_argv(o_command);
            EXPECT_TRUE(!o_argv.empty() && "gimp" == o_argv.back());
        }
        if ("flatpak" == o_command.at("method") &&
            std::string::npos != o_command.at("command").find("org.gimp.GIMP")) {
            b_flatpak = true;
            const auto o_argv = catalog::install_argv(o_command);
            EXPECT_TRUE(!o_argv.empty() && "org.gimp.GIMP" == o_argv.back());
        }
    }
    EXPECT_TRUE(b_apt && b_flatpak);
    const auto o_trimmed_catalog = parse_catalog(R"({"schema": 1, "applications": [
        {"id":"trim.app","name":"Trim","purpose":"Views example files.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"install":{"apt":"  trim-package  "},
         "homepage":"  https://example.org/trim  ",
         "about":["  https://example.org/about  "],
         "desktop_ids":["  trim.desktop  "]}
    ]})");
    const auto p_trimmed = o_trimmed_catalog.get("trim.app");
    EXPECT_TRUE(nullptr != p_trimmed);
    if (p_trimmed) {
        EXPECT_EQ(std::string("trim-package"), p_trimmed->o_install.at("apt"));
        EXPECT_EQ(std::string("https://example.org/trim"), p_trimmed->s_homepage);
        EXPECT_TRUE(1u == p_trimmed->o_about.size() &&
                    "https://example.org/about" == p_trimmed->o_about[0]);
        EXPECT_TRUE(1u == p_trimmed->o_desktop_ids.size() &&
                    "trim.desktop" == p_trimmed->o_desktop_ids[0]);
        const auto o_trimmed_commands = catalog::install_commands(*p_trimmed);
        EXPECT_TRUE(!o_trimmed_commands.empty());
        if (!o_trimmed_commands.empty()) {
            EXPECT_EQ(std::string("trim-package"), o_trimmed_commands[0].at("package"));
        }
    }
    const char *p_old_path = std::getenv("PATH");
    const std::string s_old_path = (nullptr == p_old_path) ? "" : p_old_path;
    ::setenv("PATH", "/nonexistent", 1);
    const auto o_download = catalog::install_argv(
        {{"method", "download"}, {"package", "https://example.org/app"}});
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_TRUE(o_download.empty());

    const std::map<std::string, std::string> o_flatpak_command = {
        {"method", "flatpak"}, {"package", "org.example.App"}};
    const std::string s_install_steps_dir =
        filetype_test::make_temp_directory("install-steps");
    EXPECT_FALSE(s_install_steps_dir.empty());
    util::write_text_atomic(s_install_steps_dir + "/apt-get", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_install_steps_dir + "/sudo", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_install_steps_dir.c_str(), 1);
    const auto o_install_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(3u, o_install_steps.size());
    if (3u == o_install_steps.size()) {
        EXPECT_EQ(std::string("sudo, -n, apt-get, install, -y, flatpak"),
                  util::join(o_install_steps[0], ", "));
        EXPECT_EQ(std::string("flatpak, remote-add, --user, --if-not-exists, flathub, "
                              "https://flathub.org/repo/flathub.flatpakrepo"),
                  util::join(o_install_steps[1], ", "));
        EXPECT_EQ(std::string("flatpak, install, --user, -y, flathub, org.example.App"),
                  util::join(o_install_steps[2], ", "));
    }
    const std::string s_no_helper_dir =
        filetype_test::make_temp_directory("install-no-helper");
    util::write_text_atomic(s_no_helper_dir + "/apt-get", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_no_helper_dir.c_str(), 1);
    EXPECT_TRUE(catalog::install_argv_steps(o_flatpak_command).empty());
    const std::string s_flatpak_present_dir =
        filetype_test::make_temp_directory("install-flatpak-present");
    util::write_text_atomic(s_flatpak_present_dir + "/flatpak", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_flatpak_present_dir.c_str(), 1);
    const auto o_present_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(2u, o_present_steps.size());
    if (2u == o_present_steps.size()) {
        EXPECT_EQ(std::string("flatpak, remote-add, --user, --if-not-exists, flathub, "
                              "https://flathub.org/repo/flathub.flatpakrepo"),
                  util::join(o_present_steps[0], ", "));
        EXPECT_EQ(std::string("flatpak, install, --user, -y, flathub, org.example.App"),
                  util::join(o_present_steps[1], ", "));
    }
    const char *p_old_data_home = std::getenv("XDG_DATA_HOME");
    const std::string s_old_data_home =
        (nullptr == p_old_data_home) ? "" : p_old_data_home;
    const std::string s_remote_data_home =
        filetype_test::make_temp_directory("flatpak-remote-data");
    util::write_text_atomic(
        s_remote_data_home + "/flatpak/repo/config",
        "[remote \"flathub\"]\nurl=https://flathub.org/repo/\n");
    ::setenv("XDG_DATA_HOME", s_remote_data_home.c_str(), 1);
    const auto o_configured_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(1u, o_configured_steps.size());
    if (1u == o_configured_steps.size()) {
        EXPECT_EQ(std::string("flatpak, install, --user, -y, flathub, org.example.App"),
                  util::join(o_configured_steps[0], ", "));
    }
    const std::string s_commented_data_home =
        filetype_test::make_temp_directory("flatpak-remote-commented");
    util::write_text_atomic(
        s_commented_data_home + "/flatpak/repo/config",
        "# [remote \"flathub\"]\n; [remote \"flathub\"]\n[remote \"other\"]\n");
    ::setenv("XDG_DATA_HOME", s_commented_data_home.c_str(), 1);
    const auto o_unconfigured_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(2u, o_unconfigured_steps.size());
    if (2u == o_unconfigured_steps.size()) {
        EXPECT_EQ(std::string("flatpak, remote-add, --user, --if-not-exists, flathub, "
                              "https://flathub.org/repo/flathub.flatpakrepo"),
                  util::join(o_unconfigured_steps[0], ", "));
    }
    if (s_old_data_home.empty()) {
        ::unsetenv("XDG_DATA_HOME");
    } else {
        ::setenv("XDG_DATA_HOME", s_old_data_home.c_str(), 1);
    }
    const std::string s_pkexec_provider_dir =
        filetype_test::make_temp_directory("install-pkexec-provider");
    util::write_text_atomic(s_pkexec_provider_dir + "/pkexec", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_pkexec_provider_dir + "/apt-get", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_pkexec_provider_dir.c_str(), 1);
    const auto o_pkexec_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(3u, o_pkexec_steps.size());
    if (3u == o_pkexec_steps.size()) {
        EXPECT_EQ(std::string("pkexec, apt-get, install, -y, flatpak"),
                  util::join(o_pkexec_steps[0], ", "));
    }
    const std::string s_dnf_provider_dir =
        filetype_test::make_temp_directory("install-dnf-provider");
    util::write_text_atomic(s_dnf_provider_dir + "/sudo", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_dnf_provider_dir + "/dnf", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_dnf_provider_dir.c_str(), 1);
    const auto o_dnf_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(3u, o_dnf_steps.size());
    if (3u == o_dnf_steps.size()) {
        EXPECT_EQ(std::string("sudo, -n, dnf, install, -y, flatpak"),
                  util::join(o_dnf_steps[0], ", "));
    }
    const std::string s_pacman_provider_dir =
        filetype_test::make_temp_directory("install-pacman-provider");
    util::write_text_atomic(s_pacman_provider_dir + "/pkexec", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_pacman_provider_dir + "/pacman", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_pacman_provider_dir.c_str(), 1);
    const auto o_pacman_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(3u, o_pacman_steps.size());
    if (3u == o_pacman_steps.size()) {
        EXPECT_EQ(std::string("pkexec, pacman, -S, --noconfirm, flatpak"),
                  util::join(o_pacman_steps[0], ", "));
    }
    const std::string s_yum_provider_dir =
        filetype_test::make_temp_directory("install-yum-provider");
    util::write_text_atomic(s_yum_provider_dir + "/sudo", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_yum_provider_dir + "/yum", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_yum_provider_dir.c_str(), 1);
    const auto o_yum_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(3u, o_yum_steps.size());
    if (3u == o_yum_steps.size()) {
        EXPECT_EQ(std::string("sudo, -n, yum, install, -y, flatpak"),
                  util::join(o_yum_steps[0], ", "));
    }
    const std::string s_zypper_provider_dir =
        filetype_test::make_temp_directory("install-zypper-provider");
    util::write_text_atomic(s_zypper_provider_dir + "/sudo", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_zypper_provider_dir + "/zypper", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_zypper_provider_dir.c_str(), 1);
    const auto o_zypper_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(3u, o_zypper_steps.size());
    if (3u == o_zypper_steps.size()) {
        EXPECT_EQ(std::string("sudo, -n, zypper, --non-interactive, install, flatpak"),
                  util::join(o_zypper_steps[0], ", "));
    }
    const std::string s_apk_provider_dir =
        filetype_test::make_temp_directory("install-apk-provider");
    util::write_text_atomic(s_apk_provider_dir + "/sudo", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_apk_provider_dir + "/apk", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_apk_provider_dir.c_str(), 1);
    const auto o_apk_steps = catalog::install_argv_steps(o_flatpak_command);
    EXPECT_EQ(3u, o_apk_steps.size());
    if (3u == o_apk_steps.size()) {
        EXPECT_EQ(std::string("sudo, -n, apk, add, flatpak"),
                  util::join(o_apk_steps[0], ", "));
    }
    const std::string s_multi_provider_dir =
        filetype_test::make_temp_directory("install-multi-provider");
    util::write_text_atomic(s_multi_provider_dir + "/pkexec", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_multi_provider_dir + "/apt-get", "#!/bin/sh\n", 0755);
    util::write_text_atomic(s_multi_provider_dir + "/dnf", "#!/bin/sh\n", 0755);
    ::setenv("PATH", s_multi_provider_dir.c_str(), 1);
    const auto o_multi_attempts = catalog::install_argv_attempts(o_flatpak_command);
    EXPECT_EQ(3u, o_multi_attempts.size());
    if (3u == o_multi_attempts.size()) {
        EXPECT_EQ(2u, o_multi_attempts[0].size());
        if (2u == o_multi_attempts[0].size()) {
            EXPECT_EQ(std::string("pkexec, apt-get, install, -y, flatpak"),
                      util::join(o_multi_attempts[0][0], ", "));
            EXPECT_EQ(std::string("pkexec, dnf, install, -y, flatpak"),
                      util::join(o_multi_attempts[0][1], ", "));
        }
    }
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }

    // About candidates: every application has at least two distinct HTTP(S)
    // URLs and no search pages.
    for (const auto &p_app : o_catalog.applications) {
        const auto o_urls = catalog::about_candidates(p_app, nullptr);
        EXPECT_TRUE(o_urls.size() >= 2u);
        std::set<std::string> o_seen;
        for (const std::string &s_url : o_urls) {
            EXPECT_TRUE(util::starts_with(s_url, "http://") || util::starts_with(s_url, "https://"));
            EXPECT_TRUE(std::string::npos == s_url.find(" ") && std::string::npos == s_url.find("\n"));
            EXPECT_TRUE(std::string::npos == s_url.find("/search?"));
            EXPECT_TRUE(o_seen.insert(s_url).second);
        }
    }
    const auto p_helix = o_catalog.get("com.github.helix");
    const auto o_helix_urls = catalog::about_candidates(p_helix, nullptr);
    EXPECT_TRUE(4u <= o_helix_urls.size() && "https://helix-editor.com/" == o_helix_urls[0] &&
                "https://github.com/helix-editor/helix" == o_helix_urls[1] &&
                "https://docs.helix-editor.com/" == o_helix_urls[2]);
    const auto p_vim = o_catalog.get("org.vim.Vim");
    const auto o_vim_urls = catalog::about_candidates(p_vim, nullptr);
    EXPECT_TRUE(3u <= o_vim_urls.size() && "https://www.vim.org/" == o_vim_urls[0] &&
                "https://en.wikipedia.org/wiki/Vim_(text_editor)" == o_vim_urls[1] &&
                "https://github.com/vim/vim" == o_vim_urls[2]);
    EXPECT_TRUE(about::category_for_url("https://xournalpp.github.io/") == "Project");
    EXPECT_TRUE(about::category_for_url("https://gitlab.gnome.org/GNOME/evince") == "Repository");

    // Purpose-role consistency reports implied missing roles.
    const catalog::application_catalog_c o_bad_roles = parse_catalog(R"({
      "schema": 1,
      "applications": [{
        "id": "bad.purpose", "name": "Bad Purpose",
        "purpose": "Raster image editor for retouching and conversion.",
        "kind": "gui", "maturity": "stable", "popularity": 10,
        "usefulness": "primary", "roles": ["view"],
        "handles": {"categories": ["image"]}, "install": {"apt": "bad-purpose"}
      }]
    })");
    const auto o_role_errors = o_bad_roles.validate();
    EXPECT_TRUE(!o_role_errors.empty());
    EXPECT_CONTAINS(o_role_errors[0], "bad.purpose");
    EXPECT_CONTAINS(o_role_errors[0], "edit");
    EXPECT_CONTAINS(o_role_errors[0], "convert");

    // Every application must record at least one valid install hint.
    const catalog::application_catalog_c o_missing_install = parse_catalog(R"({
      "schema": 1,
      "applications": [{
        "id": "bad.install", "name": "No Install", "purpose": "Views files.",
        "kind": "gui", "maturity": "stable", "popularity": 10,
        "usefulness": "general", "roles": ["view"],
        "handles": {"categories": ["text"]}, "install": {}
      }]
    })");
    const std::vector<std::string> o_install_errors = o_missing_install.validate();
    EXPECT_TRUE(!o_install_errors.empty());
    EXPECT_CONTAINS(util::join(o_install_errors, "|"), "install must record");
    const catalog::application_catalog_c o_bad_install = parse_catalog(R"({
      "schema": 1,
      "applications": [
        {"id": "bad.method", "name": "Bad Method", "purpose": "Views files.",
         "kind": "gui", "maturity": "stable", "popularity": 10, "usefulness": "general",
         "roles": ["view"], "handles": {"categories": ["text"]},
         "install": {"pigeon": "message"}},
        {"id": "bad.empty", "name": "Empty Hint", "purpose": "Views files.",
         "kind": "gui", "maturity": "stable", "popularity": 10, "usefulness": "general",
         "roles": ["view"], "handles": {"categories": ["text"]},
         "install": {"apt": "  "}}
      ]
    })");
    const std::string s_install_errors = util::join(o_bad_install.validate(), "|");
    EXPECT_CONTAINS(s_install_errors, "unknown install method pigeon");
    EXPECT_CONTAINS(s_install_errors, "install.apt must not be empty");

    // Malformed catalogs are refused with the reason.
    auto expect_bad = [](const std::string &s_text, const std::string &s_needle) {
        bool b_failed = false;
        std::string s_message;
        try {
            parse_catalog(s_text);
        } catch (const catalog::catalog_error_c &o_error) {
            b_failed = true;
            s_message = o_error.what();
        }
        EXPECT_TRUE(b_failed);
        EXPECT_CONTAINS(s_message, s_needle);
    };
    expect_bad(R"({"schema":1,"applications":[{"id":"bad.app","name":"Bad","purpose":"Bad entry",
      "kind":"gui","maturity":"ancient","popularity":10,"usefulness":"general",
      "handles":{"categories":["text"]},"install":{}}]})", "maturity");
    expect_bad(R"({"schema":1,"applications":[{"id":"bad.flatpak","name":"Bad","purpose":"Bad flatpak",
      "kind":"gui","maturity":"stable","popularity":1,"usefulness":"general",
      "handles":{"categories":["text"]},
      "install":{"flatpak":"io.github.koodo-reader.Koodo-Reader"}}]})", "Flatpak");
    expect_bad(R"({"schema":1,"applications":[{"id":"bad.role","name":"Bad","purpose":"Bad role",
      "kind":"gui","roles":["teleporter"],"maturity":"stable","popularity":1,
      "usefulness":"general","handles":{"categories":["text"]},"install":{}}]})", "roles");
    expect_bad(R"({"schema":1,"applications":[{"id":"bad.clue","name":"Bad","purpose":"Bad clue",
      "kind":"gui","maturity":"stable","popularity":1,"usefulness":"general",
      "handles":{"categories":["text"],"clues":["nonsense"]},"install":{}}]})", "clue");
    expect_bad(R"({"schema":1,"applications":[{"id":"bad.handle","name":"Bad","purpose":"Views files.",
      "kind":"gui","maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
      "handles":{"categories":["text"],"banana":["x"]},"install":{"apt":"x"}}]})",
      "unknown handles");
    expect_bad(R"({"schema":1,"applications":[{"id":"bad.emptyhandles","name":"Bad","purpose":"Views files.",
      "kind":"gui","maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
      "handles":{"mime":[],"extensions":[]},"install":{"apt":"x"}}]})", "at least one");
    expect_bad(R"({"schema":1,"applications":[{"id":"bad.desktop","name":"Bad","purpose":"Views files.",
      "kind":"gui","maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
      "handles":{"categories":["text"]},"install":{"apt":"x"},"desktop_ids":["  "]}]})",
      "desktop_ids");
    const catalog::application_catalog_c o_bad_handles = parse_catalog(R"({
      "schema": 1, "applications": [{
        "id": "bad.handles", "name": "Bad Handles", "purpose": "Views files.",
        "kind": "gui", "maturity": "stable", "popularity": 1, "usefulness": "general",
        "roles": ["view"], "handles": {"mime": ["not a mime"], "extensions": [".txt"]},
        "install": {"apt": "x"}
      }]
    })");
    const std::string s_handle_errors = util::join(o_bad_handles.validate(), "|");
    EXPECT_CONTAINS(s_handle_errors, "invalid MIME pattern");
    EXPECT_CONTAINS(s_handle_errors, "should not start with a dot");
    expect_bad(R"({"schema":1,"applications":[
      {"id":"same","name":"A","purpose":"A","kind":"gui","maturity":"stable","popularity":1,
       "usefulness":"general","handles":{"categories":["text"]},"install":{}},
      {"id":"same","name":"B","purpose":"B","kind":"gui","maturity":"stable","popularity":1,
       "usefulness":"general","handles":{"categories":["text"]},"install":{}}]})", "duplicate");
    const catalog::application_catalog_c o_invalid_urls = parse_catalog(R"({
      "schema": 1, "applications": [
        {"id":"first","name":"First","purpose":"Views files.","kind":"gui","maturity":"stable",
         "popularity":50,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"homepage":"ftp://example.org/first",
         "install":{"url":"example.org/download"},
         "desktop_ids":["org.example.Shared.desktop"]},
        {"id":"second","name":"Second","purpose":"Edits files.","kind":"gui","maturity":"stable",
         "popularity":50,"usefulness":"general","roles":["edit"],
         "handles":{"categories":["text"]},"desktop_ids":["org.example.Shared.desktop"]}
      ]
    })");
    const auto o_url_errors = o_invalid_urls.validate();
    const std::string s_errors = util::join(o_url_errors, "|");
    EXPECT_CONTAINS(s_errors, "homepage");
    EXPECT_CONTAINS(s_errors, "install.url");
    EXPECT_CONTAINS(s_errors, "duplicate desktop_id");
    const catalog::application_catalog_c o_space_url = parse_catalog(R"({
      "schema": 1, "applications": [
        {"id":"space","name":"Space","purpose":"Views files.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"homepage":"https://example.org/a b",
         "install":{"apt":"x"}}
      ]
    })");
    EXPECT_CONTAINS(util::join(o_space_url.validate(), "|"), "homepage");
    const auto p_space = o_space_url.get("space");
    EXPECT_TRUE(nullptr != p_space);
    if (p_space) {
        bool b_has_invalid = false;
        for (const std::string &s_url : catalog::about_candidates(p_space, nullptr)) {
            if ("https://example.org/a b" == s_url) {
                b_has_invalid = true;
            }
        }
        EXPECT_FALSE(b_has_invalid);
    }
    expect_bad(R"({"schema":1,"applications":[{"id":"space.about","name":"Space",
      "purpose":"Views files.","kind":"gui","maturity":"stable","popularity":1,
      "usefulness":"general","roles":["view"],"handles":{"categories":["text"]},
      "about":["https://example.org/a b"],"install":{"apt":"x"}}]})", "about");
    const catalog::application_catalog_c o_hostless_urls = parse_catalog(R"({
      "schema": 1, "applications": [
        {"id":"empty.host","name":"Empty Host","purpose":"Views files.","kind":"gui",
         "maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"homepage":"https://","install":{"apt":"x"}},
        {"id":"empty.install","name":"Empty Install","purpose":"Views files.","kind":"gui",
         "maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"install":{"url":"https:///download"}}
      ]
    })");
    const std::string s_hostless_errors = util::join(o_hostless_urls.validate(), "|");
    EXPECT_CONTAINS(s_hostless_errors, "homepage");
    EXPECT_CONTAINS(s_hostless_errors, "install.url");
    const catalog::application_catalog_c o_bad_authority_urls = parse_catalog(R"({
      "schema": 1, "applications": [
        {"id":"userinfo.only","name":"Userinfo Only","purpose":"Views files.","kind":"gui",
         "maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"homepage":"https://user@/path",
         "install":{"apt":"x"}},
        {"id":"port.only","name":"Port Only","purpose":"Views files.","kind":"gui",
         "maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"install":{"url":"https://:8080/download"}}
      ]
    })");
    const std::string s_bad_authority_errors = util::join(o_bad_authority_urls.validate(), "|");
    EXPECT_CONTAINS(s_bad_authority_errors, "homepage");
    EXPECT_CONTAINS(s_bad_authority_errors, "install.url");
    const catalog::application_catalog_c o_ipv6_url = parse_catalog(R"({
      "schema": 1, "applications": [
        {"id":"ipv6.url","name":"IPv6 URL","purpose":"Views files.","kind":"gui",
         "maturity":"stable","popularity":1,"usefulness":"general","roles":["view"],
         "handles":{"categories":["text"]},"homepage":"https://[::1]:8080/path",
         "install":{"apt":"x"}}
      ]
    })");
    EXPECT_TRUE(std::string::npos == util::join(o_ipv6_url.validate(), "|").find("homepage"));

    const char *s_fixtures = std::getenv("FILETYPE_FIXTURES");
    if (nullptr != s_fixtures) {
        const mime::type_index_c o_index = mime::type_index_c::load();
        const desktop::application_index_c o_installed(o_index, false);

        const std::string s_fixture_dir = s_fixtures;
        auto recommend_fixture = [&](const std::string &s_name) {
            const identify::identification_o o_id =
                identify::identify(s_fixture_dir + "/" + s_name, o_index);
            catalog::recommendation_o o_recommendation =
                catalog::recommend(o_id, o_installed, o_catalog, o_index);
            return std::make_pair(o_id, o_recommendation);
        };

        // Catalog matches specificity.
        const auto o_png_matches =
            o_catalog.matches("image/png", "png", "image", &o_index);
        bool b_gimp_match = false;
        for (const auto &o_match : o_png_matches) {
            if (o_match.p_application->s_id == "org.gimp.GIMP") {
                b_gimp_match = true;
                EXPECT_TRUE(o_match.i_match_score >= 100);
            }
        }
        EXPECT_TRUE(b_gimp_match);

        // Recommendation for a PNG: installed Test Image Viewer first, GIMP
        // available with about URLs.
        const auto o_png = recommend_fixture("sample.png");
        EXPECT_FALSE(o_png.second.b_unhandled);
        EXPECT_FALSE(o_png.second.o_installed.empty());
        if (!o_png.second.o_installed.empty()) {
            EXPECT_EQ(std::string("Test Image Viewer"), o_png.second.o_installed[0].s_name);
            EXPECT_EQ(std::string("https://example.org/test-image-viewer"),
                      o_png.second.o_installed[0].about_url());
        }
        EXPECT_TRUE(has_name(o_png.second.o_available, "GIMP"));
        const auto *p_gimp_offer = find_name(o_png.second.o_available, "GIMP");
        EXPECT_TRUE(nullptr != p_gimp_offer && "https://www.gimp.org/" == p_gimp_offer->about_url());

        // AppImage and GGUF specifics.
        const auto o_appimage = recommend_fixture("sample.AppImage");
        EXPECT_TRUE(has_name(o_appimage.second.o_available, "AppImage Activator"));
        EXPECT_FALSE(has_name(o_appimage.second.o_available, "Flatpak"));
        const auto o_gguf = recommend_fixture("sample.gguf");
        for (const char *s_name : {"llama.cpp", "LM Studio", "Ollama", "KoboldCpp", "Netron",
                                   "Text Generation WebUI", "llama-cpp-python", "Python GGUF"}) {
            EXPECT_TRUE(has_name(o_gguf.second.o_available, s_name));
        }
        EXPECT_FALSE(has_name(o_gguf.second.o_available, "PyTorch"));
        EXPECT_FALSE(has_name(o_gguf.second.o_available, "ONNX Runtime"));
        const auto *p_llama = find_name(o_gguf.second.o_available, "llama.cpp");
        EXPECT_TRUE(nullptr != p_llama && 100 == p_llama->i_match_score &&
                    "Runner" == p_llama->role_label());
        const auto o_onnx = recommend_fixture("sample.onnx");
        EXPECT_TRUE(has_name(o_onnx.second.o_available, "ONNX Runtime"));
        EXPECT_TRUE(has_name(o_onnx.second.o_available, "Netron"));
        EXPECT_FALSE(has_name(o_onnx.second.o_available, "llama.cpp"));
        const auto o_kml = recommend_fixture("sample.kml");
        EXPECT_TRUE(3u <= o_kml.second.o_available.size() &&
                    "Google Earth Pro" == o_kml.second.o_available[0].s_name &&
                    "QGIS" == o_kml.second.o_available[1].s_name &&
                    "Marble" == o_kml.second.o_available[2].s_name);
        const auto o_pkpass = recommend_fixture("sample.pkpass");
        for (const char *s_name : {"GNOME PKPASS Integration", "Passes", "KDE Itinerary",
                                   "pkpass (Python)"}) {
            EXPECT_TRUE(has_name(o_pkpass.second.o_available, s_name));
        }
        EXPECT_TRUE(4u <= o_pkpass.second.o_available.size() &&
                    o_pkpass.second.o_available[3].i_match_score >= 100);
        const auto o_py = recommend_fixture("sample.py");
        EXPECT_TRUE(!o_py.second.o_available.empty());
        const auto *p_python_offer = find_name(o_py.second.o_available, "Python");
        EXPECT_TRUE(nullptr != p_python_offer && p_python_offer->i_match_score <= 60 &&
                    "Runner" == p_python_offer->role_label());
        const auto o_json = recommend_fixture("sample.json");
        const auto *p_jq = find_name(o_json.second.o_available, "jq");
        EXPECT_TRUE(nullptr != p_jq && p_jq->i_match_score <= 60 &&
                    "Processor" == p_jq->role_label());
        const auto o_docker = recommend_fixture("Dockerfile");
        EXPECT_FALSE(o_docker.second.o_available.empty());
        if (!o_docker.second.o_available.empty()) {
            EXPECT_EQ(std::string("Visual Studio Code"), o_docker.second.o_available[0].s_name);
            EXPECT_EQ(140, o_docker.second.o_available[0].i_match_score);
            EXPECT_CONTAINS(o_docker.second.o_available[0].o_reasons[0], "Dockerfile");
        }
        const auto o_unknown = recommend_fixture("sample.custom");
        EXPECT_TRUE(o_unknown.second.b_unhandled && !o_unknown.second.o_available.empty() &&
                    !o_unknown.second.o_notes.empty());

        // Relevant grouping preserves the ranked order inside each group.
        const auto o_groups = catalog::group_available_applications(
            o_gguf.second.o_available, o_gguf.first.s_category);
        bool b_python_library_grouped = false;
        for (const auto &o_group : o_groups) {
            for (const auto &o_app : o_group.second) {
                if ("llama-cpp-python" == o_app.s_name) {
                    b_python_library_grouped =
                        "Auxiliary tools" == o_group.first;
                }
            }
        }
        EXPECT_TRUE(b_python_library_grouped);

        // Every known fixture type gets at least one candidate.
        int i_checked = 0;
        for (const auto &o_type : o_index.types()) {
            if (util::starts_with(o_type.first, "inode/")) {
                continue;
            }
            const auto o_exts = o_index.extensions_for(o_type.first);
            identify::identification_o o_id;
            o_id.s_path = "question.custom";
            o_id.s_mime = o_type.first;
            o_id.s_description = o_index.description(o_type.first);
            o_id.s_category = o_index.category(o_type.first);
            o_id.s_category_label = mime::category_label(o_id.s_category);
            o_id.s_source = "mime";
            o_id.d_confidence = 1.0;
            o_id.o_magic.s_mime = o_type.first;
            if (!o_exts.empty()) {
                o_id.o_extension.s_suffix = o_exts[0];
                o_id.o_extension.s_mime = o_type.first;
            }
            o_id.b_exists = true;
            const catalog::recommendation_o o_rec =
                catalog::recommend(o_id, o_installed, o_catalog, o_index);
            ++i_checked;
            EXPECT_TRUE(!o_rec.o_installed.empty() || !o_rec.o_available.empty());
        }
        EXPECT_TRUE(i_checked >= 10);

        // Project context ranking: a CMakeLists.txt marker promotes TeX Live.
        const std::string s_base = util::dirname(s_fixture_dir);
        const std::string s_project_root = filetype_test::temp_root() + "/project-context";
        const std::string s_project = s_project_root + "/project";
        const std::string s_plain_paper = s_project_root + "/plain-paper.tex";
        util::write_text_atomic(s_project + "/CMakeLists.txt", "project(x)\n");
        util::write_text_atomic(s_project + "/paper.tex", "\\documentclass{article}\n");
        util::write_text_atomic(s_plain_paper, "\\documentclass{article}\n");
        const identify::identification_o o_outside_id =
            identify::identify(s_plain_paper, o_index);
        const identify::identification_o o_inside_id =
            identify::identify(s_project + "/paper.tex", o_index);
        const catalog::recommendation_o o_outside =
            catalog::recommend(o_outside_id, o_installed, o_catalog, o_index);
        const catalog::recommendation_o o_inside =
            catalog::recommend(o_inside_id, o_installed, o_catalog, o_index);
        (void)s_base;
        const auto *p_outside_tex = find_name(o_outside.o_available, "TeX Live");
        const auto *p_inside_tex = find_name(o_inside.o_available, "TeX Live");
        EXPECT_TRUE(nullptr != p_outside_tex && nullptr != p_inside_tex);
        if (nullptr != p_inside_tex) {
            EXPECT_CONTAINS(util::join(p_inside_tex->o_reasons, "|"), "source-tree");
        }
        bool b_context_note = false;
        for (const std::string &s_note : o_inside.o_notes) {
            if (std::string::npos != s_note.find("Project context")) {
                b_context_note = true;
            }
        }
        EXPECT_TRUE(b_context_note);

        // Punctuated language terms such as C++ match project context without regex errors.
        const catalog::application_catalog_c o_cpp_catalog = parse_catalog(R"({
          "schema": 1, "applications": [{
            "id": "org.example.CppCompiler", "name": "C++ Builder",
            "purpose": "Compiles C++ projects.",
            "kind": "cli", "maturity": "stable", "popularity": 50,
            "usefulness": "primary", "roles": ["compile"],
            "handles": {"mime": ["text/x-c++src"]},
            "install": {"apt": "cpp-builder"}
          }]
        })");
        const std::string s_cpp_project = s_project_root + "/cpp-project";
        util::write_text_atomic(s_cpp_project + "/CMakeLists.txt", "project(cpp)\n");
        util::write_text_atomic(s_cpp_project + "/main.cpp", "int main() { return 0; }\n");
        identify::identification_o o_cpp_id;
        o_cpp_id.s_path = s_cpp_project + "/main.cpp";
        o_cpp_id.s_mime = "text/x-c++src";
        o_cpp_id.s_category = "code";
        o_cpp_id.b_exists = true;
        const catalog::recommendation_o o_cpp_rec =
            catalog::recommend(o_cpp_id, o_installed, o_cpp_catalog, o_index);
        const auto *p_cpp_builder = find_name(o_cpp_rec.o_available, "C++ Builder");
        EXPECT_TRUE(nullptr != p_cpp_builder);
        if (nullptr != p_cpp_builder) {
            EXPECT_CONTAINS(util::join(p_cpp_builder->o_reasons, "|"), "source-tree");
        }

        // The install summary reports changes honestly.
        catalog::application_catalog_c o_small = parse_catalog(R"({
          "schema": 1, "applications": [{
            "id": "org.example.TestVectorEditor", "name": "Test Vector Editor",
            "purpose": "Vector graphics editor for diagrams and illustrations.",
            "kind": "gui", "maturity": "stable", "popularity": 50,
            "usefulness": "primary", "roles": ["edit", "view"],
            "handles": {"mime": ["image/png"], "extensions": ["png"], "categories": ["image"]},
            "install": {"apt": "test-vector-editor"},
            "desktop_ids": ["test-vector.desktop"], "binary": "test-vector-editor"
          }]
        })");
        auto p_vector = o_small.applications[0];
        catalog::ranked_application_o o_candidate;
        o_candidate.s_identifier = p_vector->s_id;
        o_candidate.s_name = p_vector->s_name;
        o_candidate.s_purpose = p_vector->s_purpose;
        o_candidate.s_kind = "gui";
        o_candidate.s_maturity = "stable";
        o_candidate.o_popularity = 50;
        o_candidate.s_usefulness = "primary";
        o_candidate.o_install = p_vector->o_install;
        o_candidate.s_source = "catalog";
        o_candidate.p_catalog = p_vector;
        o_candidate.o_roles = p_vector->o_roles;
        desktop::installed_application_o o_vector_desktop;
        o_vector_desktop.s_desktop_id = "test-vector.desktop";
        o_vector_desktop.s_name = "Test Vector Editor";
        o_vector_desktop.s_executable = "/bin/true";
        o_vector_desktop.s_exec_line = "/bin/true %f";
        o_vector_desktop.o_mime_types = {"image/png"};
        o_vector_desktop.s_source_path =
            filetype_test::temp_root() + "/test-vector.desktop";
        std::map<std::string, desktop::installed_application_o> o_after_entries;
        o_after_entries["test-vector.desktop"] = o_vector_desktop;
        desktop::mime_defaults_o o_before_defaults;
        desktop::mime_defaults_o o_after_defaults;
        o_after_defaults.o_defaults["image/png"] = {"test-vector.desktop"};
        desktop::application_index_c o_before(o_index, {}, o_before_defaults, false);
        desktop::application_index_c o_after(o_index, o_after_entries, o_after_defaults, false);
        const auto o_summary = catalog::install_change_summary(
            o_candidate, &o_png.first, o_before, o_after, 0);
        const std::string s_summary = util::join(o_summary, "\n");
        EXPECT_CONTAINS(s_summary, "New application: Test Vector Editor is now installed (test-vector.desktop).");
        EXPECT_CONTAINS(s_summary, "Handler registered the new application: yes (test-vector.desktop registers image/png).");
        EXPECT_CONTAINS(s_summary, "Default for image/png: changed from none to Test Vector Editor.");
        const auto o_failed = catalog::install_change_summary(o_candidate, &o_png.first, o_before, o_before, 7);
        EXPECT_CONTAINS(util::join(o_failed, "\n"), "exited with code 7");
    }
    // Intent matrix: for each category, a fitting tool outranks a non-fitting
    // tool for the same MIME type, and a focused tool outranks a general one.
    const auto o_intent_catalog = parse_catalog(R"({"schema": 1, "applications": [
        {"id":"intent.viewer","name":"Intent Viewer","purpose":"Views images.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["view"],
         "handles":{"mime":["image/png"]},"install":{"apt":"intent-viewer"}},
        {"id":"intent.converter","name":"Intent Converter","purpose":"Converts images.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["convert"],
         "handles":{"mime":["image/png"]},"install":{"apt":"intent-converter"}},
        {"id":"intent.editor","name":"Intent Editor","purpose":"Edits source code.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["edit","view"],
         "handles":{"mime":["text/x-python"]},"install":{"apt":"intent-editor"}},
        {"id":"intent.runner","name":"Intent Runner","purpose":"Runs Python scripts.","kind":"cli",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["run"],
         "handles":{"mime":["text/x-python"]},"install":{"apt":"intent-runner"}},
        {"id":"intent.extractor","name":"Intent Extractor","purpose":"Extracts archive contents.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["extract"],
         "handles":{"mime":["application/zip"]},"install":{"apt":"intent-extractor"}},
        {"id":"intent.inspector","name":"Intent Inspector","purpose":"Inspects archive contents.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["inspect"],
         "handles":{"mime":["application/zip"]},"install":{"apt":"intent-inspector"}},
        {"id":"intent.focused","name":"Intent Focused","purpose":"Views example files.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","scope":"focused",
         "roles":["view"],"handles":{"mime":["application/x-example"]},
         "install":{"apt":"intent-focused"}},
        {"id":"intent.general","name":"Intent General","purpose":"Views example files.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"primary","scope":"general",
         "roles":["view"],"handles":{"mime":["application/x-example"]},
         "install":{"apt":"intent-general"}},
        {"id":"intent.manager","name":"Intent Manager","purpose":"Manages folders.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["manage"],
         "handles":{"mime":["inode/directory"]},"install":{"apt":"intent-manager"}},
        {"id":"intent.browser","name":"Intent Browser","purpose":"Views folders.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general","roles":["view"],
         "handles":{"mime":["inode/directory"]},"install":{"apt":"intent-browser"}},
        {"id":"intent.perkind","name":"Intent Per Kind","purpose":"Edits documents.","kind":"gui",
         "maturity":"stable","popularity":50,"usefulness":"general",
         "usefulness_by_category":{"document":"primary"},
         "roles":["edit"],"handles":{"mime":["application/pdf"]},"install":{"apt":"intent-perkind"}}
      ]})");
    EXPECT_TRUE(o_intent_catalog.validate().empty());
    auto intent_first = [&](const std::string &s_mime, const std::string &s_category,
                            const std::string &s_intent) {
        const auto o_matches = o_intent_catalog.matches(s_mime, "", s_category, nullptr, false,
                                                         {}, s_intent);
        return o_matches.empty() ? std::string() : o_matches[0].p_application->s_name;
    };
    EXPECT_EQ(std::string("Intent Viewer"), intent_first("image/png", "image", "view"));
    EXPECT_EQ(std::string("Intent Converter"), intent_first("image/png", "image", "convert"));
    EXPECT_EQ(std::string("Intent Editor"), intent_first("text/x-python", "code", "edit"));
    EXPECT_EQ(std::string("Intent Runner"), intent_first("text/x-python", "code", "run"));
    EXPECT_EQ(std::string("Intent Extractor"), intent_first("application/zip", "archive", "extract"));
    EXPECT_EQ(std::string("Intent Inspector"), intent_first("application/zip", "archive", "inspect"));
    EXPECT_EQ(std::string("Intent Manager"), intent_first("inode/directory", "directory", "manage"));
    EXPECT_EQ(std::string("Intent Focused"),
              intent_first("application/x-example", "data", ""));
    const auto p_perkind = o_intent_catalog.get("intent.perkind");
    EXPECT_TRUE(nullptr != p_perkind && "primary" == p_perkind->usefulness_for("document") &&
                "general" == p_perkind->usefulness_for("image"));
    bool b_bad_scope_rejected = false;
    try {
        const auto o_bad_scope = parse_catalog(R"({"schema": 1, "applications": [
            {"id":"bad.scope","name":"Bad Scope","purpose":"Views files.","kind":"gui",
             "maturity":"stable","popularity":50,"usefulness":"general","scope":"narrow",
             "roles":["view"],"handles":{"categories":["text"]},"install":{"apt":"x"}}
          ]})");
        (void)o_bad_scope;
    } catch (const catalog::catalog_error_c &) {
        b_bad_scope_rejected = true;
    }
    EXPECT_TRUE(b_bad_scope_rejected);
    return filetype_test::finish("application-catalog-test");
}
