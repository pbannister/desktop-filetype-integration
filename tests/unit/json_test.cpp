#include "test_harness.h"
#include "util/json.h"

using filetype::json::value_c;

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
