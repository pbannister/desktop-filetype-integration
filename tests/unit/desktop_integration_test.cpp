#include "desktop/desktop_application.h"
#include "integration/desktop_integration.h"
#include "launch/file_launcher.h"
#include "test_harness.h"
#include "util/paths.h"
#include "util/text.h"

#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

using namespace filetype;

namespace {

std::string make_temp_directory() {
    return filetype_test::make_temp_directory("filetype-integration-test");
}

}  // namespace

int main() {
    const std::string s_base = make_temp_directory();
    EXPECT_FALSE(s_base.empty());
    ::setenv("HOME", (s_base + "/home").c_str(), 1);
    ::setenv("XDG_DATA_HOME", (s_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_base + "/config").c_str(), 1);
    ::setenv("XDG_CACHE_HOME", (s_base + "/cache").c_str(), 1);
    ::setenv("XDG_DATA_DIRS", (s_base + "/xdg").c_str(), 1);
    ::setenv("XDG_CONFIG_DIRS", (s_base + "/xdgconfig").c_str(), 1);
    ::setenv("XDG_CURRENT_DESKTOP", "", 1);
    ::setenv("FILETYPE_INTEGRATION_NO_GIO", "1", 1);
    ::setenv("FILETYPE_MIME_TYPES_FILE", (s_base + "/missing.types").c_str(), 1);
    ::setenv("FILETYPE_EXECUTABLE", "~/bin/filetype", 1);
    EXPECT_EQ(s_base + "/home/bin/filetype", launch::handler_exec_path());
    ::setenv("FILETYPE_EXECUTABLE", "/usr/local/../bin/filetype", 1);
    EXPECT_EQ(std::string("/usr/bin/filetype"), launch::handler_exec_path());
    ::setenv("FILETYPE_EXECUTABLE", "/usr/bin/filetype", 1);
    ::setenv("FILETYPE_INTEGRATION_REQUIRE_SANDBOX", "1", 1);
    const std::string s_launch_bin = s_base + "/launchbin";
    util::write_text_atomic(s_launch_bin + "/nautilus", "#!/bin/sh\nexit 0\n", 0755);
    const char *p_old_path = std::getenv("PATH");
    const std::string s_old_path = (nullptr == p_old_path) ? "" : p_old_path;
    ::setenv("PATH", (s_launch_bin + ":" + s_old_path).c_str(), 1);
    const launch::launch_result_o o_reveal =
        launch::reveal_in_file_manager("sub/file.txt", true);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_TRUE(o_reveal.b_ok);
    EXPECT_EQ(3u, o_reveal.o_command.size());
    if (3u == o_reveal.o_command.size()) {
        EXPECT_TRUE(util::path_is_absolute(o_reveal.o_command[2]));
        EXPECT_TRUE(util::ends_with(o_reveal.o_command[2], "/sub/file.txt"));
    }
    util::write_text_atomic(s_launch_bin + "/nautilus", "#!/nonexistent\n", 0755);
    util::write_text_atomic(s_launch_bin + "/xdg-open", "#!/bin/sh\nexit 0\n", 0755);
    ::setenv("PATH", (s_launch_bin + ":" + s_old_path).c_str(), 1);
    const launch::launch_result_o o_reveal_fallback =
        launch::reveal_in_file_manager("sub/file.txt", false);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_TRUE(o_reveal_fallback.b_ok);
    if (!o_reveal_fallback.o_command.empty()) {
        EXPECT_TRUE(util::ends_with(o_reveal_fallback.o_command[0], "/xdg-open"));
    }
    util::write_text_atomic(s_launch_bin + "/gnome-text-editor", "#!/nonexistent\n", 0755);
    util::write_text_atomic(s_launch_bin + "/gedit", "#!/bin/sh\nexit 0\n", 0755);
    ::setenv("PATH", (s_launch_bin + ":" + s_old_path).c_str(), 1);
    const launch::launch_result_o o_editor_fallback =
        launch::open_as_text("sub/file.txt", nullptr, false);
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    EXPECT_TRUE(o_editor_fallback.b_ok);
    if (!o_editor_fallback.o_command.empty()) {
        EXPECT_TRUE(util::ends_with(o_editor_fallback.o_command[0], "/gedit"));
        EXPECT_TRUE(util::path_is_absolute(o_editor_fallback.o_command[1]));
        EXPECT_TRUE(util::ends_with(o_editor_fallback.o_command[1], "/sub/file.txt"));
    }

    // Fixings for the sandbox desktop.
    util::write_text_atomic(
        s_base + "/xdg/mime/globs2",
        "50:text/plain:*.txt\n50:image/png:*.png\n50:application/pdf:*.pdf\n"
        "50:application/x-custom-format:*.custom\n50:application/zip:*.zip\n"
        "50:application/vnd.apple.pkpass:*.pkpass\n");
    util::write_text_atomic(
        s_base + "/xdg/applications/test-editor.desktop",
        "[Desktop Entry]\nType=Application\nName=Test Editor\nExec=/bin/true %f\n"
        "MimeType=text/plain;\n");
    util::write_text_atomic(
        s_base + "/xdg/applications/test-broken.desktop",
        "[Desktop Entry]\nType=Application\nName=Test Broken Viewer\nExec=/nonexistent/prog %f\n"
        "MimeType=image/png;\n");
    util::write_text_atomic(
        s_base + "/config/mimeapps.list",
        "[Default Applications]\ntext/plain=test-editor.desktop;\n"
        "image/png=test-broken.desktop;\n");
    EXPECT_EQ(0, ::chmod((s_base + "/config/mimeapps.list").c_str(), 0600));

    // MimeAppsEditor behavior.
    util::write_text_atomic(
        s_base + "/editor.list",
        "[Default Applications]\nImage/PNG = old.desktop;\ntext/plain = editor.desktop;\n");
    const std::string s_bom_list = s_base + "/bom-editor.list";
    util::write_text_atomic(
        s_bom_list,
        "\xef\xbb\xbf[Default Applications]\ntext/plain=bom.desktop;\n");
    integration::mimeapps_editor_c o_bom_editor(s_bom_list);
    EXPECT_EQ(std::string("bom.desktop"), o_bom_editor.get("text/plain"));
    integration::mimeapps_editor_c o_editor(s_base + "/editor.list");
    EXPECT_EQ(std::string("old.desktop"), o_editor.get("image/png"));
    EXPECT_EQ(std::string("editor.desktop"), o_editor.get("text/plain"));
    EXPECT_TRUE(o_editor.set("image/png", "new.desktop"));
    EXPECT_TRUE(o_editor.set("TEXT/PLAIN", ""));
    EXPECT_EQ(std::string(""), o_editor.get("text/plain"));
    EXPECT_TRUE(o_editor.set("text/plain", "readded.desktop"));
    EXPECT_FALSE(o_editor.set("text/plain", "readded.desktop"));
    EXPECT_FALSE(o_editor.set("application/x-missing", ""));
    EXPECT_TRUE(o_editor.set("application/x-added", "added.desktop"));
    EXPECT_EQ(std::string("added.desktop"), o_editor.get("application/x-added"));
    EXPECT_TRUE(o_editor.set("image/png", ""));
    EXPECT_EQ(std::string(""), o_editor.get("image/png"));
    EXPECT_EQ(std::string("added.desktop"), o_editor.get("application/x-added"));
    const std::string s_dup_editor_list = s_base + "/dup-editor.list";
    util::write_text_atomic(
        s_dup_editor_list,
        "[Default Applications]\ntext/plain=first.desktop;\ntext/plain=second.desktop;\n");
    integration::mimeapps_editor_c o_dup_editor(s_dup_editor_list);
    EXPECT_EQ(std::string("second.desktop"), o_dup_editor.get("text/plain"));
    EXPECT_TRUE(o_dup_editor.set("text/plain", "updated.desktop"));
    EXPECT_EQ(std::string("updated.desktop"), o_dup_editor.get("text/plain"));
    std::string s_dup_backup;
    EXPECT_TRUE(o_dup_editor.save(s_dup_backup));
    const auto o_dup_after_update = desktop::read_mimeapps(s_dup_editor_list);
    EXPECT_EQ(std::string("updated.desktop"),
              o_dup_after_update.at("Default Applications").at("text/plain").at(0));
    EXPECT_TRUE(o_dup_editor.set("text/plain", ""));
    EXPECT_EQ(std::string(""), o_dup_editor.get("text/plain"));
    EXPECT_TRUE(o_dup_editor.save(s_dup_backup));
    const auto o_dup_after_remove = desktop::read_mimeapps(s_dup_editor_list);
    const auto o_dup_section = o_dup_after_remove.find("Default Applications");
    EXPECT_TRUE(o_dup_section == o_dup_after_remove.end() ||
                o_dup_section->second.count("text/plain") == 0);

    EXPECT_EQ(std::string("/opt/100%%/filetype"),
              integration::desktop_quote("/opt/100%/filetype"));
    EXPECT_EQ(std::string("\"/opt/my app/100%%/filetype\""),
              integration::desktop_quote("/opt/my app/100%/filetype"));
    EXPECT_EQ(std::string("\"line\nbreak\""), integration::desktop_quote("line\nbreak"));
    EXPECT_EQ(std::string("\"tab\there\""), integration::desktop_quote("tab\there"));
    const std::string s_entry = integration::desktop_entry_text(
        "/opt/my app/filetype", {"text/plain"});
    EXPECT_CONTAINS(s_entry, "Exec=\"/opt/my app/filetype\" handle %f\n");
    EXPECT_CONTAINS(s_entry, "TryExec=/opt/my app/filetype\n");
    EXPECT_CONTAINS(s_entry, "StartupWMClass=filetype\n");
    EXPECT_CONTAINS(s_entry, "MimeType=text/plain;\n");
    const std::string s_escaped_entry =
        integration::desktop_entry_text("/opt/a\\b\nc/filetype", {"text/plain"});
    EXPECT_CONTAINS(s_escaped_entry, "TryExec=/opt/a\\\\b\\nc/filetype\n");

    EXPECT_CONTAINS(integration::desktop_entry_text("/opt/a$b/filetype", {"text/plain"}),
                    "Exec=\"/opt/a\\\\$b/filetype\" handle %f\n");
    for (const std::string s_program :
         {"/opt/a$b/filetype", "/opt/a`b/filetype", "/opt/a\"b/filetype", "/opt/a\\b/filetype",
          "/opt/a\nb/filetype", "/opt/a 100%/filetype"}) {
        const std::string s_round_trip = s_base + "/round-trip.desktop";
        EXPECT_TRUE(util::write_text_atomic(
            s_round_trip, integration::desktop_entry_text(s_program, {"text/plain"})));
        const auto o_values = desktop::parse_desktop_entry(s_round_trip);
        const std::vector<std::string> o_command =
            desktop::command_for_file(o_values.at("Exec"), "/tmp/a.txt");
        EXPECT_EQ(3u, o_command.size());
        EXPECT_EQ(s_program, o_command.empty() ? "" : o_command[0]);
        EXPECT_EQ(s_program, o_values.at("TryExec"));
    }

    const mime::type_index_c o_index = mime::type_index_c::load();
    const auto o_mime_types = integration::handler_mime_types(o_index);
    bool b_has_custom = false;
    bool b_has_inode = false;
    for (const std::string &s_mime : o_mime_types) {
        if ("application/x-custom-format" == s_mime) {
            b_has_custom = true;
        }
        if (util::starts_with(s_mime, "inode/")) {
            b_has_inode = true;
        }
    }
    EXPECT_TRUE(b_has_custom);
    EXPECT_FALSE(b_has_inode);
    const desktop::application_index_c o_apps(o_index);
    desktop::installed_application_o o_empty_handler;
    o_empty_handler.s_desktop_id = "empty-handler.desktop";
    o_empty_handler.s_name = "Empty Handler";
    o_empty_handler.o_mime_types = {"text/plain"};
    o_empty_handler.b_executable_available = true;
    desktop::installed_application_o o_good_handler;
    o_good_handler.s_desktop_id = "good-handler.desktop";
    o_good_handler.s_name = "Good Handler";
    o_good_handler.s_exec_line = "/bin/true %f";
    o_good_handler.s_executable = "/bin/true";
    o_good_handler.o_mime_types = {"text/plain"};
    o_good_handler.b_executable_available = true;
    const std::map<std::string, desktop::installed_application_o> o_handlers = {
        {"empty-handler.desktop", o_empty_handler},
        {"good-handler.desktop", o_good_handler}};
    desktop::mime_defaults_o o_handler_defaults;
    o_handler_defaults.o_defaults["text/plain"] = {"empty-handler.desktop"};
    const desktop::application_index_c o_handler_apps(o_index, o_handlers, o_handler_defaults,
                                                      false);
    const launch::launch_result_o o_text_fallback =
        launch::open_as_text("file.txt", &o_handler_apps, true);
    EXPECT_TRUE(o_text_fallback.b_ok);
    if (o_text_fallback.b_ok) {
        EXPECT_EQ(std::string("/bin/true"), o_text_fallback.o_command[0]);
    }

    // Dry run writes nothing.
    const integration::install_result_o o_dry =
        integration::install_handler(o_index, o_apps, true, false, true);
    EXPECT_TRUE(o_dry.b_ok && o_dry.b_dry_run);
    EXPECT_TRUE(o_dry.i_handler_mime_types >= 5);
    EXPECT_FALSE(util::path_exists(paths::handler_desktop_path()));

    // Real install.
    const integration::install_result_o o_installed =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_TRUE(o_installed.b_ok && !o_installed.b_dry_run);
    EXPECT_TRUE(util::path_is_file(paths::handler_desktop_path()));
    EXPECT_TRUE(util::path_is_file(paths::handler_icon_path()));
    EXPECT_TRUE(util::path_is_file(paths::handler_manifest_path()));
    const std::string s_desktop = util::read_text_file(paths::handler_desktop_path(), b_has_custom);
    EXPECT_CONTAINS(s_desktop, "Name=Discover Applications…\n");
    EXPECT_CONTAINS(s_desktop, " handle %f\n");
    EXPECT_CONTAINS(s_desktop, "MimeType=");
    EXPECT_NOT_CONTAINS(s_desktop, "inode/directory");
    const std::string s_mimeapps = util::read_text_file(paths::writable_mimeapps_path(), b_has_custom);
    struct stat o_mimeapps_status;
    EXPECT_EQ(0, ::stat(paths::writable_mimeapps_path().c_str(), &o_mimeapps_status));
    EXPECT_EQ(0600, static_cast<int>(o_mimeapps_status.st_mode & 0777));
    EXPECT_CONTAINS(s_mimeapps, "text/plain=test-editor.desktop;\n");
    EXPECT_CONTAINS(s_mimeapps, "image/png=filetype-handler.desktop;\n");
    EXPECT_CONTAINS(s_mimeapps, "application/pdf=filetype-handler.desktop;\n");
    bool b_manifest_present = false;
    const json::value_c o_manifest = integration::read_manifest(b_manifest_present);
    EXPECT_TRUE(b_manifest_present);
    const json::value_c *p_previous = o_manifest.member("previous_defaults");
    EXPECT_TRUE(nullptr != p_previous && p_previous->string_or("image/png") ==
                                             "test-broken.desktop");
    EXPECT_TRUE(nullptr != p_previous && p_previous->string_or("application/pdf").empty());

    const integration::install_result_o o_again =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_TRUE(o_again.b_ok);
    EXPECT_EQ(0, o_again.i_defaults_set);
    bool b_manifest_again = false;
    const json::value_c o_manifest_again = integration::read_manifest(b_manifest_again);
    EXPECT_TRUE(b_manifest_again);
    EXPECT_FALSE(o_manifest_again.string_or("mimeapps_backup").empty());

    const integration::handler_status_o o_status = integration::handler_status(o_index, o_apps);
    EXPECT_TRUE(o_status.b_installed && o_status.b_desktop_entry_present && o_status.b_icon_present);
    EXPECT_TRUE(o_status.i_defaults_owned >= 3);
    EXPECT_EQ(0, ::unlink(paths::handler_icon_path().c_str()));
    const integration::handler_status_o o_missing_icon_status =
        integration::handler_status(o_index, o_apps);
    EXPECT_TRUE(o_missing_icon_status.b_installed);
    EXPECT_FALSE(o_missing_icon_status.b_icon_present);
    EXPECT_CONTAINS(util::join(o_missing_icon_status.o_notes, "|"), "icon is missing");

    // A choice the user makes after installing survives uninstall.
    std::string s_modified = util::read_text_file(paths::writable_mimeapps_path(), b_has_custom);
    s_modified = util::replace_all(
        s_modified, "application/x-custom-format=filetype-handler.desktop;",
        "application/x-custom-format=test-editor.desktop;");
    util::write_text_atomic(paths::writable_mimeapps_path(), s_modified, 0600);
    const integration::uninstall_result_o o_uninstalled = integration::uninstall_handler(false);
    EXPECT_TRUE(o_uninstalled.b_ok);
    EXPECT_TRUE(o_uninstalled.i_restored_defaults >= 1);
    EXPECT_TRUE(o_uninstalled.i_kept_user_defaults >= 1);
    EXPECT_FALSE(util::path_exists(paths::handler_desktop_path()));
    EXPECT_FALSE(util::path_exists(paths::handler_manifest_path()));
    EXPECT_FALSE(util::path_exists(util::dirname(paths::handler_manifest_path()) + "/backups"));
    const std::string s_after = util::read_text_file(paths::writable_mimeapps_path(), b_has_custom);
    EXPECT_EQ(0, ::stat(paths::writable_mimeapps_path().c_str(), &o_mimeapps_status));
    EXPECT_EQ(0600, static_cast<int>(o_mimeapps_status.st_mode & 0777));
    EXPECT_CONTAINS(s_after, "application/x-custom-format=test-editor.desktop;");
    EXPECT_CONTAINS(s_after, "image/png=test-broken.desktop;");
    EXPECT_NOT_CONTAINS(s_after, "application/pdf=");
    EXPECT_NOT_CONTAINS(s_after, "filetype-handler.desktop");

    // Second uninstall refuses.
    const integration::uninstall_result_o o_second = integration::uninstall_handler(false);
    EXPECT_FALSE(o_second.b_ok);
    EXPECT_FALSE(o_second.o_notes.empty());

    // A write failure is reported instead of claiming success.
    const std::string s_fail_base = s_base + "/fail";
    ::setenv("XDG_DATA_HOME", (s_fail_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_fail_base + "/config").c_str(), 1);
    util::write_text_atomic(s_fail_base + "/data/applications", "not a directory\n");
    const integration::install_result_o o_write_failed =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_FALSE(o_write_failed.b_ok);
    EXPECT_CONTAINS(util::join(o_write_failed.o_notes, "|"), "Could not write");
    EXPECT_FALSE(util::path_exists(paths::handler_manifest_path()));

    // A backup failure is reported before an existing entry is overwritten.
    const std::string s_backup_base = s_base + "/backup-fail";
    ::setenv("XDG_DATA_HOME", (s_backup_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_backup_base + "/config").c_str(), 1);
    util::write_text_atomic(s_backup_base + "/data/applications/filetype-handler.desktop",
                            "[Desktop Entry]\nType=Application\nName=Old Handler\n");
    util::write_text_atomic(s_backup_base + "/data/gnome-filetype-integration/backups",
                            "not a directory\n");
    const integration::install_result_o o_backup_failed =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_FALSE(o_backup_failed.b_ok);
    EXPECT_CONTAINS(util::join(o_backup_failed.o_notes, "|"), "Could not back up");

    // A manifest failure is reported after files were written.
    const std::string s_manifest_base = s_base + "/manifest-fail";
    ::setenv("XDG_DATA_HOME", (s_manifest_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_manifest_base + "/config").c_str(), 1);
    util::write_text_atomic(s_manifest_base + "/data/gnome-filetype-integration",
                            "not a directory\n");
    const integration::install_result_o o_manifest_failed =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_FALSE(o_manifest_failed.b_ok);
    EXPECT_CONTAINS(util::join(o_manifest_failed.o_notes, "|"), "Could not write");
    EXPECT_TRUE(util::path_is_file(paths::handler_desktop_path()));
    EXPECT_FALSE(util::path_exists(paths::handler_manifest_path()));

    // A mimeapps save failure is reported after the handler files were written.
    const std::string s_mimeapps_base = s_base + "/mimeapps-fail";
    ::setenv("XDG_DATA_HOME", (s_mimeapps_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_mimeapps_base + "/config-file").c_str(), 1);
    util::write_text_atomic(s_mimeapps_base + "/config-file", "not a directory\n");
    const integration::install_result_o o_mimeapps_failed =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_FALSE(o_mimeapps_failed.b_ok);
    EXPECT_CONTAINS(util::join(o_mimeapps_failed.o_notes, "|"), "Could not write");
    EXPECT_TRUE(util::path_is_file(paths::handler_desktop_path()));
    EXPECT_FALSE(util::path_exists(paths::handler_manifest_path()));

    // A mimeapps write failure removes the backup created before the write.
    if (0 != ::geteuid()) {
        const std::string s_mimeapps_write_base = s_base + "/mimeapps-write-fail";
        ::setenv("XDG_DATA_HOME", (s_mimeapps_write_base + "/data").c_str(), 1);
        ::setenv("XDG_CONFIG_HOME", (s_mimeapps_write_base + "/config").c_str(), 1);
        util::write_text_atomic(s_mimeapps_write_base + "/config/mimeapps.list",
                                "[Default Applications]\n");
        EXPECT_EQ(0, ::chmod((s_mimeapps_write_base + "/config").c_str(), 0555));
        const integration::install_result_o o_mimeapps_write_failed =
            integration::install_handler(o_index, o_apps, true, false, false);
        EXPECT_EQ(0, ::chmod((s_mimeapps_write_base + "/config").c_str(), 0755));
        EXPECT_FALSE(o_mimeapps_write_failed.b_ok);
        EXPECT_CONTAINS(util::join(o_mimeapps_write_failed.o_notes, "|"), "Could not write");
        EXPECT_FALSE(util::path_exists(s_mimeapps_write_base +
                                       "/data/gnome-filetype-integration/backups/mimeapps.list"));
    }

    // An uninstall mimeapps save failure preserves the installed files.
    const std::string s_uninstall_base = s_base + "/uninstall-fail";
    ::setenv("XDG_DATA_HOME", (s_uninstall_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_uninstall_base + "/config").c_str(), 1);
    const integration::install_result_o o_uninstall_install =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_TRUE(o_uninstall_install.b_ok);
    util::write_text_atomic(s_uninstall_base + "/data/gnome-filetype-integration/backups",
                            "not a directory\n");
    const integration::uninstall_result_o o_uninstall_failed = integration::uninstall_handler(false);
    EXPECT_FALSE(o_uninstall_failed.b_ok);
    EXPECT_CONTAINS(util::join(o_uninstall_failed.o_notes, "|"), "Could not write");
    EXPECT_TRUE(util::path_is_file(paths::handler_desktop_path()));
    EXPECT_TRUE(util::path_is_file(paths::handler_manifest_path()));

    // A backup restore failure fails uninstall and keeps the manifest and backup.
    const std::string s_restore_base = s_base + "/restore-fail";
    ::setenv("XDG_DATA_HOME", (s_restore_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_restore_base + "/config").c_str(), 1);
    util::write_text_atomic(
        s_restore_base + "/data/applications/filetype-handler.desktop",
        "[Desktop Entry]\nType=Application\nName=Old Handler\n");
    const integration::install_result_o o_restore_install =
        integration::install_handler(o_index, o_apps, true, false, false);
    EXPECT_TRUE(o_restore_install.b_ok);
    const std::string s_restore_backup =
        s_restore_base + "/data/gnome-filetype-integration/backups/filetype-handler.desktop";
    EXPECT_TRUE(util::path_is_file(s_restore_backup));
    ::unlink((s_restore_base + "/data/applications/filetype-handler.desktop").c_str());
    ::unlink((s_restore_base + "/data/applications/mimeinfo.cache").c_str());
    EXPECT_EQ(0, ::rmdir((s_restore_base + "/data/applications").c_str()));
    EXPECT_TRUE(util::write_text_atomic(s_restore_base + "/data/applications", "not a directory\n"));
    const integration::uninstall_result_o o_restore_failed = integration::uninstall_handler(false);
    EXPECT_FALSE(o_restore_failed.b_ok);
    EXPECT_CONTAINS(util::join(o_restore_failed.o_notes, "|"), "Could not restore");
    EXPECT_TRUE(util::path_is_file(s_restore_backup));
    EXPECT_TRUE(util::path_is_file(paths::handler_manifest_path()));

    // A successful backup restore preserves the original file mode.
    const std::string s_mode_base = s_base + "/mode-restore";
    ::setenv("XDG_DATA_HOME", (s_mode_base + "/data").c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (s_mode_base + "/config").c_str(), 1);
    const std::string s_old_entry = s_mode_base + "/data/applications/filetype-handler.desktop";
    util::write_text_atomic(s_old_entry, "[Desktop Entry]\nType=Application\nName=Old Handler\n");
    EXPECT_EQ(0, ::chmod(s_old_entry.c_str(), 0600));
    EXPECT_TRUE(integration::install_handler(o_index, o_apps, true, false, false).b_ok);
    EXPECT_TRUE(integration::uninstall_handler(false).b_ok);
    struct stat o_restored_status;
    EXPECT_EQ(0, ::stat(s_old_entry.c_str(), &o_restored_status));
    EXPECT_EQ(0600, static_cast<int>(o_restored_status.st_mode & 0777));
    return filetype_test::finish("desktop-integration-test");
}
