#include "test_harness.h"
#include "util/text.h"

#include <cstdlib>
#include <pwd.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace filetype;

int main() {
    const std::string s_directory = filetype_test::make_temp_directory("filetype-text-test");
    EXPECT_FALSE(s_directory.empty());
    const std::string s_target = s_directory + "/target.txt";
    const std::string s_sentinel = s_directory + "/sentinel.txt";
    EXPECT_TRUE(util::write_text_atomic(s_sentinel, "keep"));
    const std::string s_stale_temporary =
        s_directory + "/.target.txt.tmp-" + std::to_string(::getpid());
    EXPECT_EQ(0, ::symlink(s_sentinel.c_str(), s_stale_temporary.c_str()));
    EXPECT_TRUE(util::write_text_atomic(s_target, "new"));
    bool b_ok = false;
    EXPECT_EQ(std::string("keep"), util::read_text_file(s_sentinel, b_ok));
    EXPECT_TRUE(b_ok);
    EXPECT_EQ(std::string("new"), util::read_text_file(s_target, b_ok));
    EXPECT_TRUE(b_ok);
    EXPECT_EQ(0, ::unlink(s_stale_temporary.c_str()));
    EXPECT_TRUE(util::write_text_atomic(s_target, ""));
    EXPECT_EQ(std::string(""), util::read_text_file(s_target, b_ok));
    EXPECT_TRUE(b_ok);
    const std::string s_link_target = s_directory + "/linked-target.txt";
    const std::string s_link = s_directory + "/link.txt";
    EXPECT_TRUE(util::write_text_atomic(s_link_target, "old"));
    EXPECT_EQ(0, ::symlink(s_link_target.c_str(), s_link.c_str()));
    EXPECT_TRUE(util::write_text_atomic(s_link, "new"));
    struct stat o_link_status;
    EXPECT_EQ(0, ::lstat(s_link.c_str(), &o_link_status));
    EXPECT_TRUE(S_ISLNK(o_link_status.st_mode));
    EXPECT_EQ(std::string("new"), util::read_text_file(s_link_target, b_ok));
    EXPECT_TRUE(b_ok);
    const std::string s_dangling_target = s_directory + "/dangling-target.txt";
    const std::string s_dangling_link = s_directory + "/dangling.txt";
    EXPECT_EQ(0, ::symlink(s_dangling_target.c_str(), s_dangling_link.c_str()));
    EXPECT_TRUE(util::write_text_atomic(s_dangling_link, "made"));
    EXPECT_EQ(0, ::lstat(s_dangling_link.c_str(), &o_link_status));
    EXPECT_TRUE(S_ISLNK(o_link_status.st_mode));
    EXPECT_EQ(std::string("made"), util::read_text_file(s_dangling_target, b_ok));
    EXPECT_TRUE(b_ok);
    const std::string s_loop_first = s_directory + "/loop-first.txt";
    const std::string s_loop_second = s_directory + "/loop-second.txt";
    EXPECT_EQ(0, ::symlink(s_loop_second.c_str(), s_loop_first.c_str()));
    EXPECT_EQ(0, ::symlink(s_loop_first.c_str(), s_loop_second.c_str()));
    EXPECT_FALSE(util::write_text_atomic(s_loop_first, "loop"));
    const std::string s_mode_target = s_directory + "/mode.txt";
    EXPECT_TRUE(util::write_text_atomic(s_mode_target, "first"));
    EXPECT_EQ(0, ::chmod(s_mode_target.c_str(), 0600));
    EXPECT_TRUE(util::write_text_atomic(s_mode_target, "second"));
    struct stat o_mode_status;
    EXPECT_EQ(0, ::stat(s_mode_target.c_str(), &o_mode_status));
    EXPECT_EQ(0600, static_cast<int>(o_mode_status.st_mode & 0777));
    bool b_read_ok = true;
    EXPECT_EQ(std::string(""), util::read_text_file(s_directory, b_read_ok));
    EXPECT_FALSE(b_read_ok);
    EXPECT_TRUE(util::read_lines(s_directory).empty());
    EXPECT_EQ(std::string("/"), util::basename("/"));
    EXPECT_EQ(std::string("/"), util::basename("///"));
    EXPECT_EQ(std::string("file.txt"), util::basename("/tmp/file.txt"));
    EXPECT_EQ(std::string(""), util::basename(""));
    const std::vector<std::string> o_split = util::shell_split("\"a\\b\" \"c\\\"d\"");
    EXPECT_EQ(2u, o_split.size());
    if (2u == o_split.size()) {
        EXPECT_EQ(std::string("a\\b"), o_split[0]);
        EXPECT_EQ(std::string("c\"d"), o_split[1]);
    }
    const std::vector<std::string> o_continuation = util::shell_split("a\\\nb");
    EXPECT_EQ(1u, o_continuation.size());
    if (1u == o_continuation.size()) {
        EXPECT_EQ(std::string("ab"), o_continuation[0]);
    }
    const std::vector<std::string> o_crlf = util::shell_split("a\\\r\nb");
    EXPECT_EQ(1u, o_crlf.size());
    if (1u == o_crlf.size()) {
        EXPECT_EQ(std::string("ab"), o_crlf[0]);
    }
    const std::vector<std::string> o_quoted_crlf = util::shell_split("\"a\\\r\nb\"");
    EXPECT_EQ(1u, o_quoted_crlf.size());
    if (1u == o_quoted_crlf.size()) {
        EXPECT_EQ(std::string("ab"), o_quoted_crlf[0]);
    }
    EXPECT_EQ(5u, util::utf8_length("héllo"));
    EXPECT_EQ(1u, util::utf8_length("\xf0\x9f\x98\x80"));
    EXPECT_EQ(2u, util::utf8_length("\xff\xfe"));
    EXPECT_EQ(std::string("hé…"), util::truncate_text("héllo", 3));
    EXPECT_EQ(std::string("hello w…"), util::truncate_text("hello world", 8));
    EXPECT_EQ(std::string("a b…"), util::truncate_text("a   b   c", 4));
    EXPECT_EQ(std::string("abc"), util::truncate_text("abc", 5));
    EXPECT_EQ(std::string(""), util::truncate_text("abc", 0));
    EXPECT_EQ(std::string("abc"), util::truncate_text("abc", -1));
    EXPECT_EQ(std::string("…"), util::truncate_text("éé", 1));
    EXPECT_EQ(std::string("a&b<c>"), util::xml_unescape("a&amp;b&lt;c&gt;"));
    EXPECT_EQ(std::string("&lt;"), util::xml_unescape("&amp;lt;"));
    EXPECT_EQ(std::string("é"), util::xml_unescape("&#233;"));
    EXPECT_EQ(std::string("é"), util::xml_unescape("&#xE9;"));
    EXPECT_EQ(std::string("\xf0\x9f\x98\x80"), util::xml_unescape("&#x1F600;"));
    EXPECT_EQ(std::string("&bogus;"), util::xml_unescape("&bogus;"));
    EXPECT_EQ(std::string("&#99999999999999999999;"),
              util::xml_unescape("&#99999999999999999999;"));
    EXPECT_EQ(std::string("&#xFFFFFFFFFFFFFFFF;"),
              util::xml_unescape("&#xFFFFFFFFFFFFFFFF;"));
    const char *p_old_home = std::getenv("HOME");
    const std::string s_old_home = (nullptr == p_old_home) ? "" : p_old_home;
    ::setenv("HOME", "/home/tester", 1);
    EXPECT_EQ(std::string("/home/tester/file"), util::expand_user("~/file"));
    ::setenv("HOME", "relative/home", 1);
    const struct passwd *p_entry = ::getpwuid(::getuid());
    if (nullptr != p_entry && nullptr != p_entry->pw_dir) {
        EXPECT_EQ(std::string(p_entry->pw_dir) + "/file", util::expand_user("~/file"));
    }
    if (s_old_home.empty()) {
        ::unsetenv("HOME");
    } else {
        ::setenv("HOME", s_old_home.c_str(), 1);
    }
    EXPECT_EQ(std::string("unknown"), util::format_size(-1));
    EXPECT_EQ(std::string("0 B"), util::format_size(0));
    EXPECT_EQ(std::string("1.0 KiB"), util::format_size(1024));
    EXPECT_EQ(std::string("1.5 KiB"), util::format_size(1536));
    EXPECT_EQ(std::string("1.0 EiB"), util::format_size(1LL << 60));
    EXPECT_EQ(std::string("2.0 EiB"), util::format_size(2LL * (1LL << 60)));
    return filetype_test::finish("text-util-test");
}
