#pragma once

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace filetype_test {

inline std::string temp_root() {
    const char *p_base = std::getenv("FILETYPE_TEST_DIR");
    if (nullptr == p_base || '\0' == p_base[0]) {
        return "/tmp";
    }
    return std::string(p_base);
}

inline std::string make_temp_directory(const char *s_name) {
    const std::string s_template = temp_root() + "/" + s_name + "-XXXXXX";
    std::vector<char> o_buffer(s_template.begin(), s_template.end());
    o_buffer.push_back('\0');
    const char *p_created = ::mkdtemp(o_buffer.data());
    return (nullptr == p_created) ? "" : std::string(p_created);
}

inline int &failures() {
    static int i_failures = 0;
    return i_failures;
}

inline void fail(const char *s_file, int i_line, const std::string &s_message) {
    std::cerr << s_file << ':' << i_line << ": " << s_message << '\n';
    ++failures();
}

inline void expect_true(const char *s_file, int i_line, const char *s_expression, bool b_value) {
    if (!b_value) {
        fail(s_file, i_line, std::string("expected true: ") + s_expression);
    }
}

inline void expect_false(const char *s_file, int i_line, const char *s_expression, bool b_value) {
    if (b_value) {
        fail(s_file, i_line, std::string("expected false: ") + s_expression);
    }
}

template <typename type_expected, typename type_actual>
inline void expect_equal(const char *s_file, int i_line, const char *s_expression,
                         const type_expected &o_expected, const type_actual &o_actual) {
    if (!(o_expected == o_actual)) {
        std::ostringstream o_stream;
        o_stream << "expected " << s_expression << " (got [" << o_actual << "], expected ["
                 << o_expected << "])";
        fail(s_file, i_line, o_stream.str());
    }
}

inline void expect_contains(const char *s_file, int i_line, const char *s_expression,
                            const std::string &s_haystack, const std::string &s_needle) {
    if (std::string::npos == s_haystack.find(s_needle)) {
        fail(s_file, i_line,
             std::string("expected ") + s_expression + " to contain \"" + s_needle + "\"");
    }
}

inline void expect_not_contains(const char *s_file, int i_line, const char *s_expression,
                                const std::string &s_haystack, const std::string &s_needle) {
    if (std::string::npos != s_haystack.find(s_needle)) {
        fail(s_file, i_line,
             std::string("expected ") + s_expression + " not to contain \"" + s_needle + "\"");
    }
}

inline int finish(const char *s_name) {
    if (0 == failures()) {
        std::cout << s_name << ": ok\n";
        return 0;
    }
    std::cerr << s_name << ": " << failures() << " failure(s)\n";
    return 1;
}

}  // namespace filetype_test

#define EXPECT_TRUE(expression) \
    ::filetype_test::expect_true(__FILE__, __LINE__, #expression, (expression))
#define EXPECT_FALSE(expression) \
    ::filetype_test::expect_false(__FILE__, __LINE__, #expression, (expression))
#define EXPECT_EQ(expected, actual)                                                     \
    ::filetype_test::expect_equal(__FILE__, __LINE__, #expected " == " #actual, (expected), \
                                  (actual))
#define EXPECT_CONTAINS(haystack, needle) \
    ::filetype_test::expect_contains(__FILE__, __LINE__, #haystack, (haystack), (needle))
#define EXPECT_NOT_CONTAINS(haystack, needle) \
    ::filetype_test::expect_not_contains(__FILE__, __LINE__, #haystack, (haystack), (needle))
