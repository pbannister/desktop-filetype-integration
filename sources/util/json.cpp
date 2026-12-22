#include "util/json.h"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <sstream>

namespace filetype::json {
namespace {

constexpr std::size_t MAX_NESTING_DEPTH = 256;

const std::string &empty_string() {
    static const std::string s_empty;
    return s_empty;
}

const std::vector<value_c> &empty_items() {
    static const std::vector<value_c> s_empty;
    return s_empty;
}

const std::vector<std::pair<std::string, value_c>> &empty_members() {
    static const std::vector<std::pair<std::string, value_c>> s_empty;
    return s_empty;
}

// Append one code point as UTF-8.
void append_utf8(std::string &s_text, std::uint32_t u_code) {
    if (0x80 > u_code) {
        s_text.push_back(static_cast<char>(u_code));
    } else if (0x800 > u_code) {
        s_text.push_back(static_cast<char>(0xc0 | (u_code >> 6)));
        s_text.push_back(static_cast<char>(0x80 | (u_code & 0x3f)));
    } else if (0x10000 > u_code) {
        s_text.push_back(static_cast<char>(0xe0 | (u_code >> 12)));
        s_text.push_back(static_cast<char>(0x80 | ((u_code >> 6) & 0x3f)));
        s_text.push_back(static_cast<char>(0x80 | (u_code & 0x3f)));
    } else {
        s_text.push_back(static_cast<char>(0xf0 | (u_code >> 18)));
        s_text.push_back(static_cast<char>(0x80 | ((u_code >> 12) & 0x3f)));
        s_text.push_back(static_cast<char>(0x80 | ((u_code >> 6) & 0x3f)));
        s_text.push_back(static_cast<char>(0x80 | (u_code & 0x3f)));
    }
}

int hex_value(char c_digit) {
    if ('0' <= c_digit && '9' >= c_digit) {
        return c_digit - '0';
    }
    if ('a' <= c_digit && 'f' >= c_digit) {
        return c_digit - 'a' + 10;
    }
    if ('A' <= c_digit && 'F' >= c_digit) {
        return c_digit - 'A' + 10;
    }
    return -1;
}

// A recursive-descent reader over one string.  The cursor is a byte offset, and
// every error names the offset, because a malformed pass is otherwise a blank
// failure.
class reader_c {
public:
    reader_c(const std::string &s_text, std::string &s_error)
        : s_text_(s_text), s_error_(s_error) {}

    bool read_value(value_c &o_value, std::size_t u_depth = 0) {
        skip_space();
        if (u_at_ >= s_text_.size()) {
            return fail("unexpected end of input");
        }
        switch (s_text_[u_at_]) {
            case '{':
                return read_object(o_value, u_depth + 1);
            case '[':
                return read_array(o_value, u_depth + 1);
            case '"': {
                std::string s_text;
                if (!read_string(s_text)) {
                    return false;
                }
                o_value = value_c::make_string(s_text);
                return true;
            }
            case 't':
                return read_literal("true", value_c::make_boolean(true), o_value);
            case 'f':
                return read_literal("false", value_c::make_boolean(false), o_value);
            case 'n':
                return read_literal("null", value_c::make_null(), o_value);
            default:
                return read_number(o_value);
        }
    }

    bool at_end() {
        skip_space();
        return u_at_ >= s_text_.size();
    }

    std::size_t position() const {
        return u_at_;
    }

private:
    bool fail(const std::string &s_why) {
        std::ostringstream s_stream;
        s_stream << s_why << " at byte " << u_at_;
        s_error_ = s_stream.str();
        return false;
    }

    void skip_space() {
        while (u_at_ < s_text_.size()) {
            const char c_next = s_text_[u_at_];
            if (' ' == c_next || '\t' == c_next || '\n' == c_next || '\r' == c_next) {
                ++u_at_;
            } else {
                break;
            }
        }
    }

    bool read_literal(const char *s_literal, value_c o_value, value_c &o_result) {
        const std::size_t u_size = std::char_traits<char>::length(s_literal);
        if (s_text_.compare(u_at_, u_size, s_literal) != 0) {
            return fail("invalid literal");
        }
        u_at_ += u_size;
        o_result = o_value;
        return true;
    }

    bool read_hex4(std::uint32_t &u_code) {
        if (u_at_ + 4 > s_text_.size()) {
            return fail("truncated \\u escape");
        }
        u_code = 0;
        for (std::size_t u_digit = 0; u_digit < 4; ++u_digit) {
            const int i_value = hex_value(s_text_[u_at_ + u_digit]);
            if (0 > i_value) {
                u_at_ += u_digit;
                return fail("invalid \\u escape");
            }
            u_code = (u_code << 4) | static_cast<std::uint32_t>(i_value);
        }
        u_at_ += 4;
        return true;
    }

    bool read_string(std::string &s_value) {
        ++u_at_;  // the opening quote
        s_value.clear();
        for (;;) {
            if (u_at_ >= s_text_.size()) {
                return fail("unterminated string");
            }
            const char c_next = s_text_[u_at_];
            if ('"' == c_next) {
                ++u_at_;
                return true;
            }
            if (0x20 > static_cast<unsigned char>(c_next)) {
                return fail("unescaped control character in string");
            }
            const unsigned char u_byte = static_cast<unsigned char>(c_next);
            if (0x80 <= u_byte) {
                std::size_t u_length = 0;
                std::uint32_t u_code = 0;
                if (0xc2 <= u_byte && 0xe0 > u_byte) {
                    u_length = 2;
                    u_code = u_byte & 0x1f;
                } else if (0xe0 <= u_byte && 0xf0 > u_byte) {
                    u_length = 3;
                    u_code = u_byte & 0x0f;
                } else if (0xf0 <= u_byte && 0xf5 > u_byte) {
                    u_length = 4;
                    u_code = u_byte & 0x07;
                } else {
                    return fail("invalid UTF-8 in string");
                }
                if (u_at_ + u_length > s_text_.size()) {
                    return fail("truncated UTF-8 in string");
                }
                for (std::size_t u_index = 1; u_index < u_length; ++u_index) {
                    const unsigned char u_next =
                        static_cast<unsigned char>(s_text_[u_at_ + u_index]);
                    if (0x80 != (u_next & 0xc0)) {
                        return fail("invalid UTF-8 in string");
                    }
                    u_code = (u_code << 6) | (u_next & 0x3f);
                }
                if ((3 == u_length && 0x800 > u_code) ||
                    (4 == u_length && 0x10000 > u_code) ||
                    (0xd800 <= u_code && 0xe000 > u_code) || 0x10ffff < u_code) {
                    return fail("invalid UTF-8 in string");
                }
                s_value.append(s_text_, u_at_, u_length);
                u_at_ += u_length;
                continue;
            }
            if ('\\' == c_next) {
                ++u_at_;
                if (u_at_ >= s_text_.size()) {
                    return fail("unterminated escape");
                }
                const char c_escape = s_text_[u_at_];
                ++u_at_;
                switch (c_escape) {
                    case '"':
                        s_value.push_back('"');
                        break;
                    case '\\':
                        s_value.push_back('\\');
                        break;
                    case '/':
                        s_value.push_back('/');
                        break;
                    case 'b':
                        s_value.push_back('\b');
                        break;
                    case 'f':
                        s_value.push_back('\f');
                        break;
                    case 'n':
                        s_value.push_back('\n');
                        break;
                    case 'r':
                        s_value.push_back('\r');
                        break;
                    case 't':
                        s_value.push_back('\t');
                        break;
                    case 'u': {
                        std::uint32_t u_code = 0;
                        if (!read_hex4(u_code)) {
                            return false;
                        }
                        if (0xd800 <= u_code && 0xdc00 > u_code) {
                            if (2 > s_text_.size() - u_at_ || '\\' != s_text_[u_at_] ||
                                'u' != s_text_[u_at_ + 1]) {
                                return fail("unpaired high surrogate");
                            }
                            u_at_ += 2;
                            std::uint32_t u_low = 0;
                            if (!read_hex4(u_low)) {
                                return false;
                            }
                            if (0xdc00 > u_low || 0xe000 <= u_low) {
                                return fail("invalid low surrogate");
                            }
                            u_code = 0x10000 + ((u_code - 0xd800) << 10) + (u_low - 0xdc00);
                        } else if (0xdc00 <= u_code && 0xe000 > u_code) {
                            return fail("unexpected low surrogate");
                        }
                        append_utf8(s_value, u_code);
                        break;
                    }
                    default:
                        return fail("invalid escape");
                }
                continue;
            }
            s_value.push_back(c_next);
            ++u_at_;
        }
    }

    bool read_number(value_c &o_value) {
        const std::size_t u_start = u_at_;
        if (u_at_ < s_text_.size() && '-' == s_text_[u_at_]) {
            ++u_at_;
        }
        if (u_at_ >= s_text_.size() || '0' > s_text_[u_at_] || '9' < s_text_[u_at_]) {
            return fail("invalid number");
        }
        if ('0' == s_text_[u_at_]) {
            ++u_at_;
            if (u_at_ < s_text_.size() && '0' <= s_text_[u_at_] && '9' >= s_text_[u_at_]) {
                return fail("invalid number");
            }
        } else {
            while (u_at_ < s_text_.size() && '0' <= s_text_[u_at_] && '9' >= s_text_[u_at_]) {
                ++u_at_;
            }
        }
        if (u_at_ < s_text_.size() && '.' == s_text_[u_at_]) {
            ++u_at_;
            if (u_at_ >= s_text_.size() || '0' > s_text_[u_at_] || '9' < s_text_[u_at_]) {
                return fail("invalid number");
            }
            while (u_at_ < s_text_.size() && '0' <= s_text_[u_at_] && '9' >= s_text_[u_at_]) {
                ++u_at_;
            }
        }
        if (u_at_ < s_text_.size() && ('e' == s_text_[u_at_] || 'E' == s_text_[u_at_])) {
            ++u_at_;
            if (u_at_ < s_text_.size() && ('-' == s_text_[u_at_] || '+' == s_text_[u_at_])) {
                ++u_at_;
            }
            if (u_at_ >= s_text_.size() || '0' > s_text_[u_at_] || '9' < s_text_[u_at_]) {
                return fail("invalid exponent");
            }
            while (u_at_ < s_text_.size() && '0' <= s_text_[u_at_] && '9' >= s_text_[u_at_]) {
                ++u_at_;
            }
        }

        const std::string s_number = s_text_.substr(u_start, u_at_ - u_start);
        char *p_end = nullptr;
        errno = 0;
        const double d_value = std::strtod(s_number.c_str(), &p_end);
        if (nullptr == p_end || '\0' != *p_end || !std::isfinite(d_value) || ERANGE == errno) {
            return fail("number out of range");
        }
        o_value = value_c::make_number(d_value);
        return true;
    }

    bool read_array(value_c &o_value, std::size_t u_depth) {
        if (u_depth > MAX_NESTING_DEPTH) {
            return fail("nesting is too deep");
        }
        ++u_at_;  // the opening bracket
        o_value = value_c::make_array();
        skip_space();
        if (u_at_ < s_text_.size() && ']' == s_text_[u_at_]) {
            ++u_at_;
            return true;
        }
        for (;;) {
            value_c o_item;
            if (!read_value(o_item, u_depth)) {
                return false;
            }
            o_value.append_item(o_item);
            skip_space();
            if (u_at_ >= s_text_.size()) {
                return fail("unterminated array");
            }
            const char c_next = s_text_[u_at_];
            ++u_at_;
            if (']' == c_next) {
                return true;
            }
            if (',' != c_next) {
                --u_at_;
                return fail("expected ',' or ']'");
            }
        }
    }

    bool read_object(value_c &o_value, std::size_t u_depth) {
        if (u_depth > MAX_NESTING_DEPTH) {
            return fail("nesting is too deep");
        }
        ++u_at_;  // the opening brace
        o_value = value_c::make_object();
        skip_space();
        if (u_at_ < s_text_.size() && '}' == s_text_[u_at_]) {
            ++u_at_;
            return true;
        }
        for (;;) {
            skip_space();
            if (u_at_ >= s_text_.size() || '"' != s_text_[u_at_]) {
                return fail("expected a member name");
            }
            std::string s_key;
            if (!read_string(s_key)) {
                return false;
            }
            if (nullptr != o_value.member(s_key)) {
                return fail("duplicate object member");
            }
            skip_space();
            if (u_at_ >= s_text_.size() || ':' != s_text_[u_at_]) {
                return fail("expected ':'");
            }
            ++u_at_;
            value_c o_member;
            if (!read_value(o_member, u_depth)) {
                return false;
            }
            o_value.set_member(s_key, o_member);
            skip_space();
            if (u_at_ >= s_text_.size()) {
                return fail("unterminated object");
            }
            const char c_next = s_text_[u_at_];
            ++u_at_;
            if ('}' == c_next) {
                return true;
            }
            if (',' != c_next) {
                --u_at_;
                return fail("expected ',' or '}'");
            }
        }
    }

    const std::string &s_text_;
    std::string &s_error_;
    std::size_t u_at_ = 0;
};

void write_escaped(std::ostringstream &s_stream, const std::string &s_text) {
    s_stream << '"';
    for (std::size_t u_at = 0; u_at < s_text.size(); ++u_at) {
        const char c_next = s_text[u_at];
        const unsigned char u_next = static_cast<unsigned char>(c_next);
        if (0x80 <= u_next) {
            std::size_t u_length = 0;
            std::uint32_t u_code = 0;
            bool b_valid = false;
            if (0xc2 <= u_next && 0xe0 > u_next) {
                u_length = 2;
                u_code = u_next & 0x1f;
                b_valid = true;
            } else if (0xe0 <= u_next && 0xf0 > u_next) {
                u_length = 3;
                u_code = u_next & 0x0f;
                b_valid = true;
            } else if (0xf0 <= u_next && 0xf5 > u_next) {
                u_length = 4;
                u_code = u_next & 0x07;
                b_valid = true;
            }
            if (b_valid && u_at + u_length <= s_text.size()) {
                for (std::size_t u_index = 1; u_index < u_length; ++u_index) {
                    const unsigned char u_more =
                        static_cast<unsigned char>(s_text[u_at + u_index]);
                    if (0x80 != (u_more & 0xc0)) {
                        b_valid = false;
                        break;
                    }
                    u_code = (u_code << 6) | (u_more & 0x3f);
                }
            } else {
                b_valid = false;
            }
            if (b_valid &&
                !((3 == u_length && 0x800 > u_code) ||
                  (4 == u_length && 0x10000 > u_code) ||
                  (0xd800 <= u_code && 0xe000 > u_code) || 0x10ffff < u_code)) {
                s_stream.write(s_text.data() + u_at, static_cast<std::streamsize>(u_length));
                u_at += u_length - 1;
            } else {
                s_stream << "\xef\xbf\xbd";
            }
            continue;
        }
        switch (c_next) {
            case '"':
                s_stream << "\\\"";
                break;
            case '\\':
                s_stream << "\\\\";
                break;
            case '\b':
                s_stream << "\\b";
                break;
            case '\f':
                s_stream << "\\f";
                break;
            case '\n':
                s_stream << "\\n";
                break;
            case '\r':
                s_stream << "\\r";
                break;
            case '\t':
                s_stream << "\\t";
                break;
            default:
                if (0x20 > u_next) {
                    static const char *const s_hex = "0123456789abcdef";
                    s_stream << "\\u00" << s_hex[(u_next >> 4) & 0x0f] << s_hex[u_next & 0x0f];
                } else {
                    s_stream << c_next;
                }
                break;
        }
    }
    s_stream << '"';
}

void write_number(std::ostringstream &s_stream, double d_value) {
    if (!std::isfinite(d_value)) {
        s_stream << "null";
        return;
    }
    // A whole number prints without a decimal point, so `serialNumber: 1` and
    // `formatVersion: 1` read back exactly as they were written.
    if (-1e15 < d_value && 1e15 > d_value &&
        d_value == static_cast<double>(static_cast<long long>(d_value))) {
        s_stream << static_cast<long long>(d_value);
    } else {
        s_stream << std::setprecision(std::numeric_limits<double>::max_digits10) << d_value;
    }
}

void write_indent(std::ostringstream &s_stream, int i_depth) {
    for (int i_step = 0; i_step < i_depth; ++i_step) {
        s_stream << "  ";
    }
}

void write_value(std::ostringstream &s_stream, const value_c &o_value, int i_depth) {
    switch (o_value.kind()) {
        case value_c::kind_e::null_value:
            s_stream << "null";
            break;
        case value_c::kind_e::boolean:
            s_stream << (o_value.as_boolean() ? "true" : "false");
            break;
        case value_c::kind_e::number:
            write_number(s_stream, o_value.as_number());
            break;
        case value_c::kind_e::string:
            write_escaped(s_stream, o_value.as_string());
            break;
        case value_c::kind_e::array: {
            const std::vector<value_c> &o_items = o_value.items();
            if (o_items.empty()) {
                s_stream << "[]";
                break;
            }
            s_stream << "[\n";
            for (std::size_t u_index = 0; u_index < o_items.size(); ++u_index) {
                write_indent(s_stream, i_depth + 1);
                write_value(s_stream, o_items[u_index], i_depth + 1);
                if (u_index + 1 < o_items.size()) {
                    s_stream << ',';
                }
                s_stream << '\n';
            }
            write_indent(s_stream, i_depth);
            s_stream << ']';
            break;
        }
        case value_c::kind_e::object: {
            const std::vector<std::pair<std::string, value_c>> &o_members = o_value.members();
            if (o_members.empty()) {
                s_stream << "{}";
                break;
            }
            s_stream << "{\n";
            for (std::size_t u_index = 0; u_index < o_members.size(); ++u_index) {
                write_indent(s_stream, i_depth + 1);
                write_escaped(s_stream, o_members[u_index].first);
                s_stream << ": ";
                write_value(s_stream, o_members[u_index].second, i_depth + 1);
                if (u_index + 1 < o_members.size()) {
                    s_stream << ',';
                }
                s_stream << '\n';
            }
            write_indent(s_stream, i_depth);
            s_stream << '}';
            break;
        }
    }
}

}  // namespace

bool value_c::parse(const std::string &s_text, value_c &o_value, std::string &s_error) {
    reader_c o_reader(s_text, s_error);
    value_c o_parsed;
    if (!o_reader.read_value(o_parsed)) {
        o_value = value_c();
        return false;
    }
    if (!o_reader.at_end()) {
        s_error = "trailing content after the document at byte " +
                  std::to_string(o_reader.position());
        o_value = value_c();
        return false;
    }
    o_value = o_parsed;
    return true;
}

value_c value_c::make_null() {
    return value_c();
}

value_c value_c::make_boolean(bool b_value) {
    value_c o_value;
    o_value.e_kind_ = kind_e::boolean;
    o_value.b_boolean_ = b_value;
    return o_value;
}

value_c value_c::make_number(double d_value) {
    value_c o_value;
    o_value.e_kind_ = kind_e::number;
    o_value.d_number_ = d_value;
    return o_value;
}

value_c value_c::make_int(long long i_value) {
    return make_number(static_cast<double>(i_value));
}

value_c value_c::make_string(const std::string &s_text) {
    value_c o_value;
    o_value.e_kind_ = kind_e::string;
    o_value.s_string_ = s_text;
    return o_value;
}

value_c value_c::make_array() {
    value_c o_value;
    o_value.e_kind_ = kind_e::array;
    return o_value;
}

value_c value_c::make_object() {
    value_c o_value;
    o_value.e_kind_ = kind_e::object;
    return o_value;
}

void value_c::append_item(value_c o_item) {
    if (is_array()) {
        o_items_.push_back(o_item);
    }
}

void value_c::set_member(const std::string &s_key, value_c o_value) {
    if (!is_object()) {
        return;
    }
    for (std::pair<std::string, value_c> &o_member : o_members_) {
        if (o_member.first == s_key) {
            o_member.second = o_value;
            return;
        }
    }
    o_members_.emplace_back(s_key, o_value);
}

value_c::kind_e value_c::kind() const {
    return e_kind_;
}

bool value_c::is_null() const {
    return kind_e::null_value == e_kind_;
}

bool value_c::is_boolean() const {
    return kind_e::boolean == e_kind_;
}

bool value_c::is_number() const {
    return kind_e::number == e_kind_;
}

bool value_c::is_string() const {
    return kind_e::string == e_kind_;
}

bool value_c::is_array() const {
    return kind_e::array == e_kind_;
}

bool value_c::is_object() const {
    return kind_e::object == e_kind_;
}

bool value_c::as_boolean(bool b_fallback) const {
    return is_boolean() ? b_boolean_ : b_fallback;
}

double value_c::as_number(double d_fallback) const {
    return is_number() ? d_number_ : d_fallback;
}

long long value_c::as_int(long long i_fallback) const {
    if (!is_number() || !std::isfinite(d_number_)) {
        return i_fallback;
    }
    // 2^63 is the first double above LLONG_MAX and is itself out of range.
    constexpr double d_limit = 9223372036854775808.0;
    if (d_number_ >= d_limit || d_number_ < -d_limit) {
        return i_fallback;
    }
    return static_cast<long long>(d_number_);
}

const std::string &value_c::as_string() const {
    return is_string() ? s_string_ : empty_string();
}

const std::vector<value_c> &value_c::items() const {
    return is_array() ? o_items_ : empty_items();
}

const value_c *value_c::member(const std::string &s_key) const {
    if (!is_object()) {
        return nullptr;
    }
    for (const std::pair<std::string, value_c> &o_member : o_members_) {
        if (o_member.first == s_key) {
            return &o_member.second;
        }
    }
    return nullptr;
}

const std::vector<std::pair<std::string, value_c>> &value_c::members() const {
    return is_object() ? o_members_ : empty_members();
}

std::string value_c::string_or(const std::string &s_key, const std::string &s_fallback) const {
    const value_c *p_member = member(s_key);
    if (nullptr == p_member) {
        return s_fallback;
    }
    if (p_member->is_string()) {
        return p_member->as_string();
    }
    if (p_member->is_number() || p_member->is_boolean()) {
        std::ostringstream s_stream;
        if (p_member->is_number()) {
            write_number(s_stream, p_member->as_number());
        } else {
            s_stream << (p_member->as_boolean() ? "true" : "false");
        }
        return s_stream.str();
    }
    return s_fallback;
}

bool value_c::boolean_or(const std::string &s_key, bool b_fallback) const {
    const value_c *p_member = member(s_key);
    return (nullptr != p_member) ? p_member->as_boolean(b_fallback) : b_fallback;
}

double value_c::number_or(const std::string &s_key, double d_fallback) const {
    const value_c *p_member = member(s_key);
    return (nullptr != p_member) ? p_member->as_number(d_fallback) : d_fallback;
}

long long value_c::int_or(const std::string &s_key, long long i_fallback) const {
    const value_c *p_member = member(s_key);
    return (nullptr != p_member) ? p_member->as_int(i_fallback) : i_fallback;
}

std::vector<value_c> value_c::array_or_empty(const std::string &s_key) const {
    const value_c *p_member = member(s_key);
    if (nullptr == p_member || !p_member->is_array()) {
        return std::vector<value_c>();
    }
    return p_member->items();
}

std::vector<std::string> value_c::string_array_or_empty(const std::string &s_key) const {
    std::vector<std::string> o_result;
    for (const value_c &o_item : array_or_empty(s_key)) {
        if (o_item.is_string()) {
            o_result.push_back(o_item.as_string());
        }
    }
    return o_result;
}

std::string value_c::to_text() const {
    std::ostringstream s_stream;
    write_value(s_stream, *this, 0);
    return s_stream.str();
}

}  // namespace filetype::json
