#include "test_harness.h"
#include "util/text.h"

#include <string>

using namespace filetype;

int main() {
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
    EXPECT_EQ(std::string("unknown"), util::format_size(-1));
    EXPECT_EQ(std::string("0 B"), util::format_size(0));
    EXPECT_EQ(std::string("1.0 KiB"), util::format_size(1024));
    EXPECT_EQ(std::string("1.5 KiB"), util::format_size(1536));
    EXPECT_EQ(std::string("1.0 EiB"), util::format_size(1LL << 60));
    EXPECT_EQ(std::string("2.0 EiB"), util::format_size(2LL * (1LL << 60)));
    return filetype_test::finish("text-util-test");
}
