#include "test_harness.h"
#include "util/json.h"

#include <limits>
#include <locale>

using filetype::json::value_c;

struct number_punctuation_o : std::numpunct<char> {
    char do_decimal_point() const override {
        return ',';
    }
    char do_thousands_sep() const override {
        return '.';
    }
    std::string do_grouping() const override {
        return "\3";
    }
};

int main() {
    value_c o_value;
    std::string s_error;
    EXPECT_TRUE(value_c::parse(
        R"({"name":"demo","count":95,"ratio":0.5,"items":["a","b"],"ok":true,"nil":null})",
        o_value, s_error));
    EXPECT_EQ(std::string("demo"), o_value.string_or("name"));
    EXPECT_EQ(95LL, o_value.int_or("count"));
    EXPECT_EQ(0.5, o_value.number_or("ratio"));
    EXPECT_EQ(2u, o_value.array_or_empty("items").size());
    EXPECT_TRUE(o_value.boolean_or("ok", false));
    EXPECT_TRUE(nullptr != o_value.member("nil") && o_value.member("nil")->is_null());
    EXPECT_EQ(std::string("fallback"), o_value.string_or("missing", "fallback"));

    value_c o_bad;
    EXPECT_FALSE(value_c::parse("{\"a\":}", o_bad, s_error));
    EXPECT_FALSE(value_c::parse("[1,2", o_bad, s_error));
    EXPECT_FALSE(value_c::parse("1 2", o_bad, s_error));
    EXPECT_CONTAINS(s_error, "byte 2");
    EXPECT_FALSE(value_c::parse(R"({"a":1,"a":2})", o_bad, s_error));
    EXPECT_CONTAINS(s_error, "duplicate object member");
    EXPECT_FALSE(value_c::parse(R"({"a":{"b":1},"a":2})", o_bad, s_error));
    const std::string s_deep = std::string(300, '[') + "0" + std::string(300, ']');
    EXPECT_FALSE(value_c::parse(s_deep, o_bad, s_error));
    EXPECT_CONTAINS(s_error, "nesting is too deep");
    for (const char *s_invalid :
         {"1.", "01", "+1", ".5", "1e", "1e+", "1e9999", "1e-9999", "[\"line\nbreak\"]",
          "\"\\uD800\"", "\"\\uDC00\"", "\"\\uD800x\"", "\"\xff\"", "\"\xc3\"",
          "\"\xc0\xaf\"", "\"\xed\xa0\x80\"", "\"\xf4\x90\x80\x80\""}) {
        value_c o_invalid;
        EXPECT_FALSE(value_c::parse(s_invalid, o_invalid, s_error));
        EXPECT_TRUE(!s_error.empty());
    }
    value_c o_valid;
    EXPECT_TRUE(value_c::parse("-0.5e2", o_valid, s_error));
    EXPECT_EQ(-50.0, o_valid.as_number());
    EXPECT_TRUE(value_c::parse("\"\\u00e9\"", o_valid, s_error));
    EXPECT_EQ(std::string("\xc3\xa9"), o_valid.as_string());
    EXPECT_TRUE(value_c::parse("\"\\uD83D\\uDE00\"", o_valid, s_error));
    EXPECT_EQ(std::string("\xf0\x9f\x98\x80"), o_valid.as_string());
    EXPECT_TRUE(value_c::parse("\"h\xc3\xa9\"", o_valid, s_error));
    EXPECT_EQ(std::string("h\xc3\xa9"), o_valid.as_string());
    EXPECT_EQ(std::string("null"),
              value_c::make_number(std::numeric_limits<double>::quiet_NaN()).to_text());
    EXPECT_EQ(std::string("null"),
              value_c::make_number(std::numeric_limits<double>::infinity()).to_text());
    const value_c o_precise = value_c::make_number(0.123456789012345);
    value_c o_precise_round;
    EXPECT_TRUE(value_c::parse(o_precise.to_text(), o_precise_round, s_error));
    EXPECT_EQ(0.123456789012345, o_precise_round.as_number());
    for (double d_tiny : {std::numeric_limits<double>::denorm_min(), -1e-310}) {
        value_c o_tiny;
        EXPECT_TRUE(value_c::parse(value_c::make_number(d_tiny).to_text(), o_tiny, s_error));
        EXPECT_EQ(d_tiny, o_tiny.as_number());
    }
    const value_c o_bad_utf8 = value_c::make_string(std::string("a\xff") + "b");
    value_c o_bad_utf8_round;
    EXPECT_TRUE(value_c::parse(o_bad_utf8.to_text(), o_bad_utf8_round, s_error));
    EXPECT_EQ(std::string("a\xef\xbf\xbd" "b"), o_bad_utf8_round.as_string());
    value_c o_huge;
    EXPECT_TRUE(value_c::parse("1e300", o_huge, s_error));
    EXPECT_EQ(42LL, o_huge.as_int(42));
    EXPECT_EQ(42LL, value_c::make_number(-1e300).as_int(42));
    EXPECT_EQ(42LL,
              value_c::make_number(std::numeric_limits<double>::quiet_NaN()).as_int(42));
    EXPECT_EQ(42LL, value_c::make_number(9223372036854775808.0).as_int(42));
    value_c o_huge_member = value_c::make_object();
    o_huge_member.set_member("n", value_c::make_number(1e300));
    EXPECT_EQ(42LL, o_huge_member.int_or("n", 42));

    const std::locale o_localized(std::locale::classic(), new number_punctuation_o);
    const std::locale o_previous = std::locale::global(o_localized);
    EXPECT_EQ(std::string("12345"), value_c::make_int(12345).to_text());
    EXPECT_EQ(std::string("1234.5"), value_c::make_number(1234.5).to_text());
    EXPECT_EQ(std::string("0.5"), o_value.string_or("ratio"));
    std::locale::global(o_previous);

    value_c o_built = value_c::make_object();
    o_built.set_member("schema", value_c::make_int(1));
    value_c o_layers = value_c::make_array();
    o_layers.append_item(value_c::make_string("x\"y\n"));
    o_built.set_member("layers", o_layers);
    const std::string s_text = o_built.to_text();
    value_c o_round;
    EXPECT_TRUE(value_c::parse(s_text, o_round, s_error));
    EXPECT_EQ(std::string("x\"y\n"), o_round.array_or_empty("layers")[0].as_string());
    EXPECT_TRUE(std::string::npos != s_text.find("\"schema\": 1"));
    return filetype_test::finish("json-util-test");
}
