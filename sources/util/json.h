#pragma once

#include <string>
#include <utility>
#include <vector>

namespace filetype::json {

class value_c {
public:
    enum class kind_e { null_value, boolean, number, string, array, object };

    static bool parse(const std::string &s_text, value_c &o_value, std::string &s_error);

    static value_c make_null();
    static value_c make_boolean(bool b_value);
    static value_c make_number(double d_value);
    static value_c make_int(long long i_value);
    static value_c make_string(const std::string &s_text);
    static value_c make_array();
    static value_c make_object();

    void append_item(value_c o_item);
    void set_member(const std::string &s_key, value_c o_value);

    kind_e kind() const;
    bool is_null() const;
    bool is_boolean() const;
    bool is_number() const;
    bool is_string() const;
    bool is_array() const;
    bool is_object() const;

    bool as_boolean(bool b_fallback = false) const;
    double as_number(double d_fallback = 0.0) const;
    long long as_int(long long i_fallback = 0) const;
    const std::string &as_string() const;
    const std::vector<value_c> &items() const;

    const value_c *member(const std::string &s_key) const;
    const std::vector<std::pair<std::string, value_c>> &members() const;

    std::string string_or(const std::string &s_key,
                          const std::string &s_fallback = std::string()) const;
    bool boolean_or(const std::string &s_key, bool b_fallback) const;
    double number_or(const std::string &s_key, double d_fallback = 0.0) const;
    long long int_or(const std::string &s_key, long long i_fallback = 0) const;
    std::vector<value_c> array_or_empty(const std::string &s_key) const;
    std::vector<std::string> string_array_or_empty(const std::string &s_key) const;

    std::string to_text() const;

private:
    kind_e e_kind_ = kind_e::null_value;
    bool b_boolean_ = false;
    double d_number_ = 0.0;
    std::string s_string_;
    std::vector<value_c> o_items_;
    std::vector<std::pair<std::string, value_c>> o_members_;
};

}  // namespace filetype::json
