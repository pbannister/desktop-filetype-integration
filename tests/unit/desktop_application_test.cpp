#include "desktop/desktop_application.h"
#include "test_harness.h"
#include "util/text.h"

#include <algorithm>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

using namespace filetype;

namespace {

std::string make_temp_directory() {
    return filetype_test::make_temp_directory("filetype-desktop-test");
}

void setup_environment(const std::string &s_base) {
    ::setenv("HOME", (s_base + "/home").c_str(), 1);
    ::setenv("XDG_DATA_HOME", (s_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_base + "/config").c_str(), 1);
    ::setenv("XDG_CACHE_HOME", (s_base + "/cache").c_str(), 1);
    ::setenv("XDG_DATA_DIRS", (s_base + "/xdg").c_str(), 1);
    ::setenv("XDG_CONFIG_DIRS", (s_base + "/xdgconfig").c_str(), 1);
    ::setenv("XDG_CURRENT_DESKTOP", "", 1);
    ::setenv("FILETYPE_INTEGRATION_NO_GIO", "1", 1);
}

void write_desktop(const std::string &s_directory, const std::string &s_name,
                   const std::string &s_text) {
    util::write_text_atomic(s_directory + "/applications/" + s_name, s_text);
}

}  // namespace

int main() {
    const std::string s_base = make_temp_directory();
    EXPECT_FALSE(s_base.empty());
    setup_environment(s_base);
    const std::string s_xdg = s_base + "/xdg";
    write_desktop(s_xdg, "test-editor.desktop",
                  "[Desktop Entry]\nType=Application\nName=Test Editor\nComment=Edit text\n"
                  "Exec=/bin/true %U\nMimeType=text/plain;\nCategories=Utility; TextEditor;\n");
    write_desktop(s_xdg, "test-terminal-editor.desktop",
                  "[Desktop Entry]\nType=Application\nName=Terminal Editor\nExec=/bin/true %f\n"
                  "Terminal=true\nMimeType=text/plain;\n");
    write_desktop(s_xdg, "test-broken.desktop",
                  "[Desktop Entry]\nType=Application\nName=Test Broken Viewer\n"
                  "Exec=/nonexistent/program %f\nMimeType=image/png;application/pdf;\n");
    write_desktop(s_xdg, "test-image-viewer.desktop",
                  "[Desktop Entry]\nType=Application\nName=Test Image Viewer\n"
                  "Exec=/bin/true %f\nMimeType=image/png;\n");
    write_desktop(s_xdg, "test-python-editor.desktop",
                  "[Desktop Entry]\nType=Application\nName=Test Python Editor\n"
                  "Exec=/bin/true %f\nMimeType=text/x-python;\n");
    write_desktop(s_xdg, "test-debugger.desktop",
                  "[Desktop Entry]\nType=Application\nName=Test Debugger\n"
                  "Exec=/bin/true %f\nMimeType=application/x-executable;\n");
    util::write_text_atomic(
        s_base + "/data/metainfo/test-editor.metainfo.xml",
        "<?xml version=\"1.0\"?><component><id>test-editor.desktop</id>"
        "<url type=\"homepage\">https://example.org/test-editor</url></component>\n");
    util::write_text_atomic(
        s_base + "/config/mimeapps.list",
        "[Default Applications]\ntext/plain = test-editor.desktop ;\n"
        "image/png = test-broken.desktop ;\n"
        "[Added Associations]\ntext/plain=test-editor.desktop;\n"
        "image/png = test-debugger.desktop ;\n"
        "[Removed Associations]\nimage/png = test-image-viewer.desktop ;\n");

    const auto o_values = desktop::parse_desktop_entry(
        s_xdg + "/applications/test-editor.desktop");
    EXPECT_EQ(std::string("Test Editor"), o_values.at("Name"));
    const std::string s_bom_entry = s_base + "/bom.desktop";
    util::write_text_atomic(
        s_bom_entry,
        "\xef\xbb\xbf[Desktop Entry]\nType=Application\nName=BOM App\nExec=/bin/true %f\n");
    EXPECT_EQ(std::string("BOM App"), desktop::parse_desktop_entry(s_bom_entry).at("Name"));
    const std::string s_bom_mimeapps = s_base + "/bom-mimeapps.list";
    util::write_text_atomic(
        s_bom_mimeapps,
        "\xef\xbb\xbf[Default Applications]\ntext/plain=bom.desktop;\n");
    const auto o_bom_sections = desktop::read_mimeapps(s_bom_mimeapps);
    EXPECT_EQ(std::string("bom.desktop"),
              o_bom_sections.at("Default Applications").at("text/plain").at(0));
    const std::string s_dup_mimeapps = s_base + "/dup-mimeapps.list";
    util::write_text_atomic(
        s_dup_mimeapps,
        "[Added Associations]\ntext/plain=first.desktop;\ntext/plain=second.desktop;\n"
        "[Removed Associations]\ntext/plain=first.desktop;\ntext/plain=third.desktop;\n");
    const auto o_dup_sections = desktop::read_mimeapps(s_dup_mimeapps);
    EXPECT_EQ(std::string("first.desktop,second.desktop"),
              util::join(o_dup_sections.at("Added Associations").at("text/plain"), ","));
    EXPECT_EQ(std::string("first.desktop,third.desktop"),
              util::join(o_dup_sections.at("Removed Associations").at("text/plain"), ","));
    EXPECT_EQ(std::string("text/plain;"), o_values.at("MimeType"));
    EXPECT_EQ(std::string("/usr/bin/vlc"),
              desktop::executable_from_command("env QT_QPA_PLATFORM=xcb /usr/bin/vlc %U"));
    EXPECT_EQ(std::string("/bin/true"),
              desktop::executable_from_command("env -i -u FOO -C /tmp /bin/true %f"));
    EXPECT_EQ(std::string("/bin/true"),
              desktop::executable_from_command("FOO=bar /bin/true %f"));
    EXPECT_EQ(std::string("my-app"),
              desktop::executable_from_command("env --unset BAR my-app %f"));
    EXPECT_EQ(std::string(""), desktop::executable_from_command("env VAR=1"));
    EXPECT_EQ(std::string("sh"),
              desktop::executable_from_command("sh -c 'exec my-app \"$@\"' my-app %f"));
    EXPECT_EQ(std::string("bash"),
              desktop::executable_from_command("env bash -c 'my-app %f'"));
    EXPECT_EQ(std::string("python3"),
              desktop::executable_from_command("env -S 'python3 -u' script.py %f"));
    EXPECT_EQ(std::string("my-app"),
              desktop::executable_from_command("env -S 'FOO=1 my-app --flag' %f"));
    EXPECT_EQ(std::string("python3"),
              desktop::executable_from_command(
                  "env --split-string='python3 -u' script.py %f"));
    EXPECT_EQ(std::string("python3"),
              desktop::executable_from_command("env -S'python3 -u' script.py %f"));
    EXPECT_EQ(std::string("/bin/true"),
              desktop::executable_from_command("env -a fake-name /bin/true %f"));
    EXPECT_EQ(std::string("/bin/true"),
              desktop::executable_from_command("env --argv0=fake-name /bin/true %f"));
    EXPECT_EQ(std::string("python3"),
              desktop::executable_from_command("/usr/bin/env python3 script.py %f"));
    EXPECT_EQ(std::string("my-app"),
              desktop::executable_from_command("/usr/bin/env -u FOO my-app %f"));
    EXPECT_EQ(std::string("/usr/bin/myenv"),
              desktop::executable_from_command("/usr/bin/myenv tool %f"));
    EXPECT_EQ(std::string("/bin/true,{file}"),
              util::join(desktop::command_template("/bin/true %f"), ","));
    EXPECT_EQ(std::string("%editor"), desktop::executable_from_command("%%editor %f"));
    EXPECT_EQ(std::string("edit%%"), desktop::executable_from_command("env -S 'edit%%%% -q' %f"));
    EXPECT_EQ(std::string("/bin/true,/tmp/a b.txt"),
              util::join(desktop::command_for_file("/bin/true %U", "/tmp/a b.txt"), ","));
    EXPECT_EQ(std::string("/bin/true,/tmp/a"),
              util::join(desktop::command_for_file("/bin/true %f %i", "/tmp/a"), ","));
    EXPECT_EQ(std::string("/bin/true,/tmp/a"),
              util::join(desktop::command_for_file("/bin/true %x %f", "/tmp/a"), ","));
    EXPECT_EQ(std::string("/bin/true,100%"),
              util::join(desktop::command_for_file("/bin/true 100%% %z", "/tmp/a"), ","));
    EXPECT_EQ(
        std::string("/bin/true,{icon},--format={file},%f,/tmp/a,--icon,my-icon"),
        util::join(desktop::command_for_file(R"(/bin/true "{icon}" "--format={file}" %%f %f %i)",
                                             "/tmp/a", "my-icon"),
                   ","));
    EXPECT_EQ(std::string("/bin/true,--icon,my-icon,/tmp/a"),
              util::join(desktop::command_for_file("/bin/true %i %f", "/tmp/a", "my-icon"), ","));
    EXPECT_EQ(std::string("/bin/true,/tmp/{icon}.txt"),
              util::join(desktop::command_for_file("/bin/true %f", "/tmp/{icon}.txt", "my-icon"),
                         ","));
    EXPECT_EQ(std::string("/bin/true,/tmp/{icon}.txt"),
              util::join(desktop::command_for_file("/bin/true %f", "/tmp/{icon}.txt"), ","));
    EXPECT_EQ(std::string("/bin/true,--open=/tmp/{file}.txt"),
              util::join(desktop::command_for_file("/bin/true --open=%f", "/tmp/{file}.txt",
                                                   "my-icon"),
                         ","));
    desktop::installed_application_o o_with_icon;
    o_with_icon.s_exec_line = "/bin/true %i %f";
    o_with_icon.s_icon = "my-icon";
    EXPECT_EQ(std::string("/bin/true,--icon,my-icon,/tmp/a"),
              util::join(o_with_icon.command_for("/tmp/a"), ","));
    o_with_icon.s_name = "My {file} App";
    o_with_icon.s_exec_line = "/bin/true --name %c --title=%c %f";
    EXPECT_EQ(std::string("/bin/true,--name,My {file} App,--title=My {file} App,/tmp/a"),
              util::join(o_with_icon.command_for("/tmp/a"), ","));
    EXPECT_EQ(std::string("/bin/true,{file}"),
              util::join(desktop::command_template("/bin/true %c %f"), ","));
    o_with_icon.s_source_path = "/apps/My %f {icon}.desktop";
    o_with_icon.s_exec_line = "/bin/true --entry %k --source=%k %%k %f";
    EXPECT_EQ(std::string("/bin/true,--entry,/apps/My %f {icon}.desktop,"
                          "--source=/apps/My %f {icon}.desktop,%k,/tmp/a"),
              util::join(o_with_icon.command_for("/tmp/a"), ","));
    EXPECT_EQ(std::string("/bin/true,{file}"),
              util::join(desktop::command_template("/bin/true %k %f"), ","));
    std::map<std::string, std::string> o_visible;
    EXPECT_TRUE(desktop::entry_is_visible(o_visible));
    o_visible["NoDisplay"] = "true";
    EXPECT_FALSE(desktop::entry_is_visible(o_visible));
    o_visible.clear();
    o_visible["Hidden"] = "true";
    EXPECT_FALSE(desktop::entry_is_visible(o_visible));

    const auto o_entries = desktop::discover_desktop_entries();
    EXPECT_EQ(6u, o_entries.size());
    EXPECT_TRUE(o_entries.count("test-terminal-editor.desktop") > 0 &&
                o_entries.at("test-terminal-editor.desktop").b_terminal);
    EXPECT_TRUE(o_entries.count("test-broken.desktop") > 0 &&
                !o_entries.at("test-broken.desktop").b_executable_available);
    EXPECT_EQ(std::string("/bin/true"), o_entries.at("test-editor.desktop").s_executable);
    const auto &o_editor_categories = o_entries.at("test-editor.desktop").o_categories;
    EXPECT_TRUE(std::find(o_editor_categories.begin(), o_editor_categories.end(), "TextEditor") !=
                o_editor_categories.end());
    EXPECT_EQ(std::string("https://example.org/test-editor"),
              desktop::application_homepage(o_entries.at("test-editor.desktop")));
    util::write_text_atomic(
        s_base + "/data/metainfo/test-amp.metainfo.xml",
        "<?xml version=\"1.0\"?><component><id>test-amp.desktop</id>"
        "<url type=\"homepage\">https://example.org/?a=1&amp;b=2</url></component>\n");
    desktop::installed_application_o o_amp;
    o_amp.s_desktop_id = "test-amp.desktop";
    EXPECT_EQ(std::string("https://example.org/?a=1&b=2"),
              desktop::application_homepage(o_amp));
    util::write_text_atomic(
        s_base + "/data/metainfo/test-notattr.metainfo.xml",
        "<?xml version=\"1.0\"?><component><id>test-notattr.desktop</id>"
        "<url nottype=\"homepage\">https://example.org/wrong</url>"
        "<url type=\"homepage\">https://example.org/right</url></component>\n");
    desktop::installed_application_o o_notattr;
    o_notattr.s_desktop_id = "test-notattr.desktop";
    EXPECT_EQ(std::string("https://example.org/right"),
              desktop::application_homepage(o_notattr));
    util::write_text_atomic(
        s_base + "/data/metainfo/test-comment.metainfo.xml",
        "<?xml version=\"1.0\"?><component><id>test-comment.desktop</id>"
        "<!-- <url type=\"homepage\">https://example.org/commented</url> -->"
        "</component>\n");
    desktop::installed_application_o o_comment;
    o_comment.s_desktop_id = "test-comment.desktop";
    EXPECT_EQ(std::string(""), desktop::application_homepage(o_comment));
    util::write_text_atomic(
        s_base + "/data/metainfo/test-gt.metainfo.xml",
        "<?xml version=\"1.0\"?><component><id>test-gt.desktop</id>"
        "<url note=\"a > b\" type=\"homepage\">https://example.org/gt</url></component>\n");
    desktop::installed_application_o o_gt;
    o_gt.s_desktop_id = "test-gt.desktop";
    EXPECT_EQ(std::string("https://example.org/gt"), desktop::application_homepage(o_gt));
    util::write_text_atomic(
        s_base + "/data/metainfo/test-close-boundary.metainfo.xml",
        "<?xml version=\"1.0\"?><component><id>test-close-boundary.desktop</id>"
        "<url note=\"a/b\" type=\"homepage\">https://example.org/real</url-extra>"
        "</url></component>\n");
    desktop::installed_application_o o_close_boundary;
    o_close_boundary.s_desktop_id = "test-close-boundary.desktop";
    EXPECT_EQ(std::string("https://example.org/real</url-extra>"),
              desktop::application_homepage(o_close_boundary));

    // A Hidden=true override in the user directory suppresses the system entry.
    util::write_text_atomic(s_base + "/data/applications/test-editor.desktop",
                            "[Desktop Entry]\nType=Application\nHidden=true\n");
    const auto o_after_hidden = desktop::discover_desktop_entries();
    EXPECT_EQ(5u, o_after_hidden.size());
    EXPECT_TRUE(o_after_hidden.count("test-editor.desktop") == 0);

    const auto o_defaults = desktop::read_mime_defaults();
    EXPECT_EQ(std::string("test-editor.desktop"), o_defaults.default_for("text/plain"));
    EXPECT_EQ(std::string("test-broken.desktop"), o_defaults.default_for("image/png"));
    EXPECT_FALSE(o_defaults.o_sources.empty());
    const std::string s_clear_config = s_base + "/clear-config-mimeapps.list";
    const std::string s_clear_system = s_base + "/clear-system-mimeapps.list";
    util::write_text_atomic(s_clear_config, "[Default Applications]\ntext/plain=;\n");
    util::write_text_atomic(s_clear_system,
                            "[Default Applications]\ntext/plain=test-editor.desktop;\n");
    const auto o_cleared_defaults =
        desktop::read_mime_defaults({s_clear_config, s_clear_system});
    EXPECT_EQ(std::string(""), o_cleared_defaults.default_for("text/plain"));
    const auto o_system_only_defaults = desktop::read_mime_defaults({s_clear_system});
    EXPECT_EQ(std::string("test-editor.desktop"),
              o_system_only_defaults.default_for("text/plain"));

    // Build a small MIME index by hand through the fixture files.
    util::write_text_atomic(s_xdg + "/mime/globs2",
                            "50:text/plain:*.txt\n50:text/x-python:*.py\n");
    util::write_text_atomic(s_xdg + "/mime/aliases", "application/x-pdf application/pdf\n");
    util::write_text_atomic(s_xdg + "/mime/subclasses",
                            "text/x-python text/plain\ntext/x-python application/x-executable\n"
                            "application/x-pdf application/pdf\n");
    ::setenv("FILETYPE_MIME_TYPES_FILE", (s_base + "/missing.types").c_str(), 1);
    const mime::type_index_c o_index = mime::type_index_c::load();
    const desktop::application_index_c o_apps(o_index, o_entries, o_defaults, false);

    const auto o_plain = o_apps.for_mime("text/plain");
    EXPECT_FALSE(o_plain.empty());
    if (!o_plain.empty()) {
        EXPECT_EQ(std::string("test-editor.desktop"), o_plain[0].s_desktop_id);
        EXPECT_EQ(std::string("default"), o_plain[0].s_match_kind);
    }
    const auto o_python = o_apps.for_mime("text/x-python");
    EXPECT_FALSE(o_python.empty());
    if (!o_python.empty()) {
        EXPECT_EQ(std::string("test-python-editor.desktop"), o_python[0].s_desktop_id);
    }
    bool b_has_debugger = false;
    for (const auto &o_application : o_python) {
        if ("test-debugger.desktop" == o_application.s_desktop_id) {
            b_has_debugger = true;
        }
    }
    EXPECT_FALSE(b_has_debugger);
    const auto *p_broken = o_apps.default_for("image/png");
    EXPECT_TRUE(nullptr != p_broken && "test-broken.desktop" == p_broken->s_desktop_id);
    EXPECT_TRUE(nullptr != p_broken && !p_broken->b_executable_available);
    bool b_png_viewer = false;
    bool b_png_added = false;
    for (const auto &o_application : o_apps.for_mime("image/png")) {
        if ("test-image-viewer.desktop" == o_application.s_desktop_id) {
            b_png_viewer = true;
        }
        if ("test-debugger.desktop" == o_application.s_desktop_id) {
            b_png_added = true;
            EXPECT_EQ(std::string("added"), o_application.s_match_kind);
        }
    }
    EXPECT_FALSE(b_png_viewer);
    EXPECT_TRUE(b_png_added);
    EXPECT_TRUE(nullptr == o_apps.default_for("application/pdf"));
    EXPECT_FALSE(o_apps.has_any_handler("application/pdf"));
    EXPECT_TRUE(o_apps.has_any_handler("image/png"));
    EXPECT_FALSE(o_apps.has_any_handler("application/x-custom-format"));
    bool b_has_pdf = false;
    for (const auto &o_application : o_apps.for_mime("application/x-pdf")) {
        (void)o_application;
        b_has_pdf = true;
    }
    EXPECT_TRUE(b_has_pdf);

    desktop::mime_defaults_o o_alias_defaults;
    o_alias_defaults.o_defaults["application/x-pdf"] = {"missing-viewer.desktop"};
    const desktop::application_index_c o_alias_apps(o_index, o_entries, o_alias_defaults, false);
    EXPECT_EQ(std::string("missing-viewer.desktop"), o_alias_apps.default_id_for("application/pdf"));
    desktop::mime_defaults_o o_canonical_defaults;
    o_canonical_defaults.o_defaults["application/pdf"] = {"test-editor.desktop"};
    const desktop::application_index_c o_canonical_apps(o_index, o_entries,
                                                        o_canonical_defaults, false);
    EXPECT_EQ(std::string("test-editor.desktop"),
              o_canonical_apps.default_id_for("application/x-pdf"));

    // The default is the first listed application that can run, across the files.
    const std::string s_list_user = s_base + "/list-user-mimeapps.list";
    const std::string s_list_system = s_base + "/list-system-mimeapps.list";
    util::write_text_atomic(s_list_user,
                            "[Default Applications]\n"
                            "text/plain=gone.desktop;test-broken.desktop;test-editor.desktop;\n"
                            "text/x-python=gone.desktop;\n"
                            "image/png=gone.desktop;test-broken.desktop;\n"
                            "application/pdf=filetype-handler.desktop;\n");
    util::write_text_atomic(s_list_system,
                            "[Default Applications]\n"
                            "text/x-python=test-python-editor.desktop;\n"
                            "application/pdf=test-editor.desktop;\n");
    const desktop::application_index_c o_list_apps(
        o_index, o_entries, desktop::read_mime_defaults({s_list_user, s_list_system}), false);
    EXPECT_EQ(std::string("test-editor.desktop"), o_list_apps.default_id_for("text/plain"));
    EXPECT_EQ(std::string("test-python-editor.desktop"),
              o_list_apps.default_id_for("text/x-python"));
    EXPECT_EQ(std::string("test-broken.desktop"), o_list_apps.default_id_for("image/png"));
    EXPECT_EQ(std::string("filetype-handler.desktop"),
              o_list_apps.default_id_for("application/pdf"));
    EXPECT_TRUE(nullptr == o_list_apps.default_for("application/pdf"));

    // An association in one file overrides the files after it.
    const std::string s_first_list = s_base + "/first-mimeapps.list";
    const std::string s_second_list = s_base + "/second-mimeapps.list";
    util::write_text_atomic(s_first_list,
                            "[Added Associations]\napplication/pdf=test-editor.desktop;\n"
                            "[Removed Associations]\nimage/png=test-debugger.desktop;\n");
    util::write_text_atomic(s_second_list,
                            "[Added Associations]\nimage/png=test-debugger.desktop;\n"
                            "[Removed Associations]\napplication/pdf=test-editor.desktop;\n");
    const desktop::application_index_c o_order_apps(
        o_index, o_entries, desktop::read_mime_defaults({s_first_list, s_second_list}), false);
    auto lists_application = [&o_order_apps](const std::string &s_mime,
                                             const std::string &s_desktop_id) {
        const auto o_applications = o_order_apps.for_mime(s_mime);
        return std::any_of(o_applications.begin(), o_applications.end(),
                           [&s_desktop_id](const desktop::installed_application_o &o_item) {
                               return s_desktop_id == o_item.s_desktop_id;
                           });
    };
    EXPECT_TRUE(lists_application("application/pdf", "test-editor.desktop"));
    EXPECT_FALSE(lists_application("image/png", "test-debugger.desktop"));

    // GIO supplies the default when the files name none.
    const std::string s_gio_bin = s_base + "/gio-bin";
    util::write_text_atomic(
        s_gio_bin + "/gio",
        "#!/bin/sh\n"
        "[ \"$LC_ALL\" = C ] || exit 1\n"
        "if [ \"$2\" = application/pdf ]; then\n"
        "    echo 'Default application for “application/pdf”: test-editor.desktop'\n"
        "    echo 'Registered applications:'\n"
        "else\n"
        "    echo \"No default applications for “$2”\"\n"
        "fi\n");
    EXPECT_EQ(0, ::chmod((s_gio_bin + "/gio").c_str(), 0755));
    const char *p_path = std::getenv("PATH");
    const std::string s_old_path = (nullptr == p_path) ? "" : p_path;
    ::setenv("PATH", (s_gio_bin + ":" + s_old_path).c_str(), 1);
    ::setenv("FILETYPE_INTEGRATION_NO_GIO", "0", 1);
    const desktop::application_index_c o_gio_apps(o_index, o_entries, desktop::mime_defaults_o(),
                                                  true);
    EXPECT_EQ(std::string("test-editor.desktop"), o_gio_apps.default_id_for("application/pdf"));
    EXPECT_EQ(std::string(""), o_gio_apps.default_id_for("text/plain"));
    ::setenv("FILETYPE_INTEGRATION_NO_GIO", "1", 1);
    ::setenv("PATH", s_old_path.c_str(), 1);

    // Visible applications honor OnlyShowIn and NotShowIn for the current desktop.
    const std::string s_visibility_xdg = s_base + "/visibility-xdg";
    util::write_text_atomic(
        s_visibility_xdg + "/applications/test-kde.desktop",
        "[Desktop Entry]\nType=Application\nName=KDE Only\nExec=/bin/true %f\nOnlyShowIn=KDE;\n");
    util::write_text_atomic(
        s_visibility_xdg + "/applications/test-gnome.desktop",
        "[Desktop Entry]\nType=Application\nName=GNOME Only\nExec=/bin/true %f\n"
        "OnlyShowIn=GNOME;\n");
    util::write_text_atomic(
        s_visibility_xdg + "/applications/test-not-gnome.desktop",
        "[Desktop Entry]\nType=Application\nName=Not GNOME\nExec=/bin/true %f\n"
        "NotShowIn=GNOME;\n");
    const auto o_visibility_entries =
        desktop::discover_desktop_entries({s_visibility_xdg}, s_base + "/visibility-home");
    const desktop::application_index_c o_visibility_apps(o_index, o_visibility_entries,
                                                         o_defaults, false);
    auto visible_ids = [](const desktop::application_index_c &o_apps) {
        std::set<std::string> o_ids;
        for (const auto &o_application : o_apps.visible_applications()) {
            o_ids.insert(o_application.s_desktop_id);
        }
        return o_ids;
    };
    ::setenv("XDG_CURRENT_DESKTOP", "GNOME", 1);
    const std::set<std::string> o_gnome_visible = visible_ids(o_visibility_apps);
    EXPECT_EQ(1u, o_gnome_visible.size());
    EXPECT_TRUE(o_gnome_visible.count("test-gnome.desktop") > 0);
    ::setenv("XDG_CURRENT_DESKTOP", "KDE", 1);
    const std::set<std::string> o_kde_visible = visible_ids(o_visibility_apps);
    EXPECT_EQ(2u, o_kde_visible.size());
    EXPECT_TRUE(o_kde_visible.count("test-kde.desktop") > 0);
    EXPECT_TRUE(o_kde_visible.count("test-not-gnome.desktop") > 0);
    ::setenv("XDG_CURRENT_DESKTOP", "GNOME-Classic", 1);
    const std::set<std::string> o_gnome_classic_visible = visible_ids(o_visibility_apps);
    EXPECT_EQ(1u, o_gnome_classic_visible.size());
    EXPECT_TRUE(o_gnome_classic_visible.count("test-gnome.desktop") > 0);
    ::setenv("XDG_CURRENT_DESKTOP", "GNOMEish", 1);
    const std::set<std::string> o_gnomeish_visible = visible_ids(o_visibility_apps);
    EXPECT_EQ(1u, o_gnomeish_visible.size());
    EXPECT_TRUE(o_gnomeish_visible.count("test-not-gnome.desktop") > 0);
    ::setenv("XDG_CURRENT_DESKTOP", "", 1);
    const std::set<std::string> o_no_desktop_visible = visible_ids(o_visibility_apps);
    EXPECT_EQ(1u, o_no_desktop_visible.size());
    EXPECT_TRUE(o_no_desktop_visible.count("test-not-gnome.desktop") > 0);

    // Symlinked directories are skipped while symlinked desktop files still work.
    const std::string s_cycle_xdg = s_base + "/cycle-xdg";
    util::write_text_atomic(
        s_cycle_xdg + "/applications/cycle.desktop",
        "[Desktop Entry]\nType=Application\nName=Cycle App\nExec=/bin/true %f\n");
    EXPECT_EQ(0, ::symlink(".", (s_cycle_xdg + "/applications/loop").c_str()));
    EXPECT_EQ(0, ::symlink("cycle.desktop",
                           (s_cycle_xdg + "/applications/alias.desktop").c_str()));
    const auto o_cycle_entries =
        desktop::discover_desktop_entries({s_cycle_xdg}, s_base + "/cycle-home");
    EXPECT_EQ(2u, o_cycle_entries.size());
    EXPECT_TRUE(o_cycle_entries.count("cycle.desktop") > 0);
    EXPECT_TRUE(o_cycle_entries.count("alias.desktop") > 0);

    const std::string s_percent_program = s_base + "/100% editor";
    EXPECT_EQ(0, ::symlink("/bin/true", s_percent_program.c_str()));
    write_desktop(s_base + "/percent-xdg", "percent.desktop",
                  "[Desktop Entry]\nType=Application\nName=Percent\nExec=\"" + s_base +
                      "/100%% editor\" %f\n");
    const auto o_percent =
        desktop::discover_desktop_entries({s_base + "/percent-xdg"}, s_base + "/percent-home");
    EXPECT_TRUE(0 < o_percent.count("percent.desktop") &&
                o_percent.at("percent.desktop").b_executable_available);

    // An entry without an Exec command is not usable.
    const std::string s_noexec_xdg = s_base + "/noexec-xdg";
    write_desktop(s_noexec_xdg, "test-noexec.desktop",
                  "[Desktop Entry]\nType=Application\nName=No Exec\nMimeType=text/plain;\n");
    write_desktop(s_noexec_xdg, "test-try-only.desktop",
                  "[Desktop Entry]\nType=Application\nName=Try Only\nTryExec=/bin/true\n");
    const auto o_noexec =
        desktop::discover_desktop_entries({s_noexec_xdg}, s_base + "/noexec-home");
    EXPECT_TRUE(o_noexec.count("test-noexec.desktop") > 0 &&
                !o_noexec.at("test-noexec.desktop").b_executable_available);
    EXPECT_TRUE(0 < o_noexec.count("test-try-only.desktop") &&
                !o_noexec.at("test-try-only.desktop").b_executable_available);

    // An executable directory path is not a usable desktop entry program.
    const std::string s_dir_exec_xdg = s_base + "/dir-exec-xdg";
    write_desktop(s_dir_exec_xdg, "test-dir-exec.desktop",
                  "[Desktop Entry]\nType=Application\nName=Dir Exec\nTryExec=" + s_base +
                      "\nExec=/bin/true %f\nMimeType=text/plain;\n");
    const auto o_dir_exec =
        desktop::discover_desktop_entries({s_dir_exec_xdg}, s_base + "/dir-exec-home");
    EXPECT_TRUE(o_dir_exec.count("test-dir-exec.desktop") > 0 &&
                !o_dir_exec.at("test-dir-exec.desktop").b_executable_available);

    // The C locale does not fall back to an arbitrary translation.
    const std::string s_localized_only_xdg = s_base + "/locale-only-xdg";
    write_desktop(s_localized_only_xdg, "test-only-localized.desktop",
                  "[Desktop Entry]\nType=Application\nName[fr]=Nom seulement\n"
                  "Exec=/bin/true %f\n");
    ::setenv("LC_ALL", "C", 1);
    const auto o_only_localized_c = desktop::discover_desktop_entries(
        {s_localized_only_xdg}, s_base + "/locale-only-home");
    EXPECT_TRUE(o_only_localized_c.empty());

    // Localized desktop names and comments follow LC_ALL/LC_MESSAGES/LANG.
    const std::string s_locale_xdg = s_base + "/locale-xdg";
    util::write_text_atomic(
        s_locale_xdg + "/applications/test-localized.desktop",
        "[Desktop Entry]\nType=Application\nName=English name\nName[fr]=Nom français\n"
        "Name[fr_FR]=Nom France\nName[fr@euro]=Nom français europe\n"
        "Name[fr_FR@euro]=Nom Europe\nComment=English comment\nComment[fr]=Commentaire français\n"
        "Comment[fr_FR]=Commentaire France\nExec=/bin/true %f\n");
    ::setenv("LC_ALL", "fr_FR.UTF-8", 1);
    const auto o_fr =
        desktop::discover_desktop_entries({s_locale_xdg}, s_base + "/locale-home");
    EXPECT_EQ(std::string("Nom France"), o_fr.at("test-localized.desktop").s_name);
    EXPECT_EQ(std::string("Commentaire France"), o_fr.at("test-localized.desktop").s_comment);
    ::setenv("LC_ALL", "fr_CA.UTF-8", 1);
    const auto o_fr_ca =
        desktop::discover_desktop_entries({s_locale_xdg}, s_base + "/locale-home");
    EXPECT_EQ(std::string("Nom français"), o_fr_ca.at("test-localized.desktop").s_name);
    EXPECT_EQ(std::string("Commentaire français"),
              o_fr_ca.at("test-localized.desktop").s_comment);
    ::setenv("LC_ALL", "fr_FR.UTF-8@euro", 1);
    const auto o_fr_euro =
        desktop::discover_desktop_entries({s_locale_xdg}, s_base + "/locale-home");
    EXPECT_EQ(std::string("Nom Europe"), o_fr_euro.at("test-localized.desktop").s_name);
    ::setenv("LC_ALL", "fr_CA.UTF-8@euro", 1);
    const auto o_fr_ca_euro =
        desktop::discover_desktop_entries({s_locale_xdg}, s_base + "/locale-home");
    EXPECT_EQ(std::string("Nom français europe"),
              o_fr_ca_euro.at("test-localized.desktop").s_name);
    ::setenv("LC_ALL", "de_DE.UTF-8", 1);
    const auto o_de =
        desktop::discover_desktop_entries({s_locale_xdg}, s_base + "/locale-home");
    EXPECT_EQ(std::string("English name"), o_de.at("test-localized.desktop").s_name);
    ::setenv("LC_ALL", "C", 1);
    util::write_text_atomic(
        s_base + "/data/flatpak/exports/share/applications/md.example.Flatpak.desktop",
        "[Desktop Entry]\nType=Application\nName=Flatpak Example\nExec=/bin/true %f\n"
        "X-Flatpak=md.example.Flatpak\nMimeType=text/plain;\n");
    const auto o_flatpak_entries = desktop::discover_desktop_entries();
    EXPECT_TRUE(o_flatpak_entries.count("md.example.Flatpak.desktop") > 0 &&
                "md.example.Flatpak" ==
                    o_flatpak_entries.at("md.example.Flatpak.desktop").s_flatpak_id);
    return filetype_test::finish("desktop-application-test");
}
