#include "test_harness.h"
#include "util/paths.h"
#include "util/text.h"

#include <cstdlib>
#include <string>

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
    return filetype_test::finish("paths-test");
}
