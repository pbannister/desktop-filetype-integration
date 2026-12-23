#include "test_harness.h"
#include "util/paths.h"
#include "util/text.h"

#include <cstdlib>
#include <pwd.h>
#include <string>
#include <unistd.h>

using namespace filetype;

int main() {
    ::setenv("HOME", "/home/tester", 1);
    ::setenv("XDG_CONFIG_HOME", "/cfg", 1);
    ::setenv("XDG_CONFIG_DIRS", "/xdgconfig1:/xdgconfig2", 1);
    ::setenv("XDG_DATA_HOME", "/data", 1);
    ::setenv("XDG_DATA_DIRS", "/usr/local/share:/usr/share", 1);
    ::setenv("XDG_CURRENT_DESKTOP", "GNOME:Ubuntu", 1);
    const std::string s_expected =
        "/cfg/gnome-mimeapps.list\n"
        "/cfg/mimeapps.list\n"
        "/xdgconfig1/gnome-mimeapps.list\n"
        "/xdgconfig1/mimeapps.list\n"
        "/xdgconfig2/gnome-mimeapps.list\n"
        "/xdgconfig2/mimeapps.list\n"
        "/data/applications/gnome-mimeapps.list\n"
        "/data/applications/mimeapps.list\n"
        "/usr/local/share/applications/gnome-mimeapps.list\n"
        "/usr/local/share/applications/mimeapps.list\n"
        "/usr/share/applications/gnome-mimeapps.list\n"
        "/usr/share/applications/mimeapps.list";
    EXPECT_EQ(s_expected, util::join(paths::mimeapps_files(), "\n"));
    ::setenv("XDG_CURRENT_DESKTOP", "", 1);
    const std::string s_generic =
        "/cfg/mimeapps.list\n"
        "/xdgconfig1/mimeapps.list\n"
        "/xdgconfig2/mimeapps.list\n"
        "/data/applications/mimeapps.list\n"
        "/usr/local/share/applications/mimeapps.list\n"
        "/usr/share/applications/mimeapps.list";
    EXPECT_EQ(s_generic, util::join(paths::mimeapps_files(), "\n"));
    ::setenv("HOME", "/home/tester/", 1);
    ::setenv("XDG_CONFIG_HOME", "/cfg/", 1);
    ::setenv("XDG_CONFIG_DIRS", "/xdgconfig1/:/xdgconfig1", 1);
    ::setenv("XDG_DATA_HOME", "/data/", 1);
    ::setenv("XDG_DATA_DIRS", "/usr/local/share/:/usr/share/:/usr/share", 1);
    EXPECT_EQ(std::string("/home/tester"), paths::home());
    EXPECT_EQ(std::string("/data"), paths::data_home());
    EXPECT_EQ(std::string("/cfg/mimeapps.list\n"
                          "/xdgconfig1/mimeapps.list\n"
                          "/data/applications/mimeapps.list\n"
                          "/usr/local/share/applications/mimeapps.list\n"
                          "/usr/share/applications/mimeapps.list"),
              util::join(paths::mimeapps_files(), "\n"));
    ::setenv("HOME", "/home/tester", 1);
    EXPECT_EQ(std::string("/home/tester"), paths::home());
    ::setenv("FILETYPE_MIME_TYPES_FILE", "/etc/./mime.types", 1);
    EXPECT_EQ(std::string("/etc/mime.types"), util::join(paths::mime_types_files(), ","));
    ::unsetenv("FILETYPE_MIME_TYPES_FILE");
    ::unsetenv("HOME");
    const struct passwd *p_entry = ::getpwuid(::getuid());
    if (nullptr != p_entry && nullptr != p_entry->pw_dir) {
        EXPECT_EQ(std::string(p_entry->pw_dir), paths::home());
    }
    ::setenv("HOME", "relative/home", 1);
    if (nullptr != p_entry && nullptr != p_entry->pw_dir) {
        EXPECT_EQ(util::path_normalize(p_entry->pw_dir), paths::home());
    }
    ::setenv("HOME", "/home/tester", 1);
    ::setenv("XDG_CURRENT_DESKTOP", ":GNOME:Ubuntu", 1);
    ::setenv("XDG_CONFIG_HOME", "/cfg", 1);
    ::setenv("XDG_CONFIG_DIRS", "/xdgconfig", 1);
    ::setenv("XDG_DATA_HOME", "/data", 1);
    ::setenv("XDG_DATA_DIRS", "/usr/share", 1);
    EXPECT_EQ(std::string("/cfg/gnome-mimeapps.list\n"
                          "/cfg/mimeapps.list\n"
                          "/xdgconfig/gnome-mimeapps.list\n"
                          "/xdgconfig/mimeapps.list\n"
                          "/data/applications/gnome-mimeapps.list\n"
                          "/data/applications/mimeapps.list\n"
                          "/usr/share/applications/gnome-mimeapps.list\n"
                          "/usr/share/applications/mimeapps.list"),
              util::join(paths::mimeapps_files(), "\n"));
    ::setenv("XDG_CURRENT_DESKTOP", "", 1);
    ::setenv("XDG_CONFIG_HOME", "/cfg", 1);
    ::setenv("XDG_CONFIG_DIRS", " /relative", 1);
    ::setenv("XDG_DATA_HOME", "/data", 1);
    ::setenv("XDG_DATA_DIRS", "/usr/share ", 1);
    EXPECT_EQ(std::string("/cfg/mimeapps.list\n"
                          "/data/applications/mimeapps.list\n"
                          "/usr/share /applications/mimeapps.list"),
              util::join(paths::mimeapps_files(), "\n"));
    EXPECT_EQ(std::string("/data/applications,"
                          "/data/flatpak/exports/share/applications,"
                          "/usr/share /applications"),
              util::join(paths::applications_dirs(), ","));
    EXPECT_TRUE(std::string::npos !=
                util::join(paths::metainfo_dirs(), ",")
                    .find("/data/flatpak/exports/share/metainfo"));
    ::setenv("XDG_DATA_HOME", "/data", 1);
    ::setenv("XDG_DATA_DIRS", "/usr/share", 1);
    EXPECT_EQ(std::string("/data/applications,"
                          "/data/flatpak/exports/share/applications,"
                          "/usr/share/applications,"
                          "/var/lib/flatpak/exports/share/applications"),
              util::join(paths::applications_dirs(), ","));
    EXPECT_TRUE(std::string::npos !=
                util::join(paths::metainfo_dirs(), ",")
                    .find("/var/lib/flatpak/exports/share/metainfo"));
    ::setenv("XDG_DATA_HOME", "/data", 1);
    ::setenv("XDG_DATA_DIRS", "/usr/share/gnome", 1);
    EXPECT_EQ(std::string("/data/applications,"
                          "/data/flatpak/exports/share/applications,"
                          "/usr/share/gnome/applications,"
                          "/var/lib/flatpak/exports/share/applications"),
              util::join(paths::applications_dirs(), ","));
    EXPECT_TRUE(std::string::npos !=
                util::join(paths::metainfo_dirs(), ",")
                    .find("/var/lib/flatpak/exports/share/metainfo"));
    return filetype_test::finish("paths-test");
}
