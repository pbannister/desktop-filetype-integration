#include "util/text.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <pwd.h>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace filetype::util {

std::string trim(const std::string &s_text) {
    std::size_t u_start = 0;
    while (u_start < s_text.size() &&
           std::isspace(static_cast<unsigned char>(s_text[u_start]))) {
        ++u_start;
    }
    std::size_t u_end = s_text.size();
    while (u_end > u_start &&
           std::isspace(static_cast<unsigned char>(s_text[u_end - 1]))) {
        --u_end;
    }
    return s_text.substr(u_start, u_end - u_start);
}

std::string strip_utf8_bom(const std::string &s_text) {
    if (3 <= s_text.size() && 0xef == static_cast<unsigned char>(s_text[0]) &&
        0xbb == static_cast<unsigned char>(s_text[1]) &&
        0xbf == static_cast<unsigned char>(s_text[2])) {
        return s_text.substr(3);
    }
    return s_text;
}

std::string to_lower(const std::string &s_text) {
    std::string s_result = s_text;
    std::transform(s_result.begin(), s_result.end(), s_result.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s_result;
}

std::string to_upper(const std::string &s_text) {
    std::string s_result = s_text;
    std::transform(s_result.begin(), s_result.end(), s_result.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s_result;
}

bool starts_with(const std::string &s_text, const std::string &s_prefix) {
    return s_text.size() >= s_prefix.size() &&
           0 == s_text.compare(0, s_prefix.size(), s_prefix);
}

bool ends_with(const std::string &s_text, const std::string &s_suffix) {
    return s_text.size() >= s_suffix.size() &&
           0 == s_text.compare(s_text.size() - s_suffix.size(), s_suffix.size(), s_suffix);
}

std::vector<std::string> split(const std::string &s_text, char c_separator) {
    std::vector<std::string> o_items;
    std::size_t u_start = 0;
    for (;;) {
        const std::size_t u_at = s_text.find(c_separator, u_start);
        if (std::string::npos == u_at) {
            o_items.push_back(s_text.substr(u_start));
            break;
        }
        o_items.push_back(s_text.substr(u_start, u_at - u_start));
        u_start = u_at + 1;
    }
    return o_items;
}

std::vector<std::string> split_whitespace(const std::string &s_text) {
    std::vector<std::string> o_items;
    std::istringstream o_stream(s_text);
    std::string s_word;
    while (o_stream >> s_word) {
        o_items.push_back(s_word);
    }
    return o_items;
}

std::string join(const std::vector<std::string> &o_items, const std::string &s_separator) {
    std::string s_result;
    for (std::size_t u_index = 0; u_index < o_items.size(); ++u_index) {
        if (0 < u_index) {
            s_result += s_separator;
        }
        s_result += o_items[u_index];
    }
    return s_result;
}

std::string replace_all(const std::string &s_text, const std::string &s_from,
                        const std::string &s_to) {
    if (s_from.empty()) {
        return s_text;
    }
    std::string s_result;
    std::size_t u_start = 0;
    for (;;) {
        const std::size_t u_at = s_text.find(s_from, u_start);
        if (std::string::npos == u_at) {
            s_result.append(s_text, u_start, s_text.size() - u_start);
            break;
        }
        s_result.append(s_text, u_start, u_at - u_start);
        s_result += s_to;
        u_start = u_at + s_from.size();
    }
    return s_result;
}

std::string basename(const std::string &s_path) {
    std::string s_clean = s_path;
    while (1 < s_clean.size() && '/' == s_clean.back()) {
        s_clean.pop_back();
    }
    if ("/" == s_clean) {
        return "/";
    }
    const std::size_t u_slash = s_clean.rfind('/');
    if (std::string::npos == u_slash) {
        return s_clean;
    }
    return s_clean.substr(u_slash + 1);
}

std::string dirname(const std::string &s_path) {
    std::string s_clean = s_path;
    while (1 < s_clean.size() && '/' == s_clean.back()) {
        s_clean.pop_back();
    }
    const std::size_t u_slash = s_clean.rfind('/');
    if (std::string::npos == u_slash) {
        return ".";
    }
    if (0 == u_slash) {
        return "/";
    }
    return s_clean.substr(0, u_slash);
}

std::string stem(const std::string &s_path) {
    const std::string s_name = basename(s_path);
    const std::size_t u_dot = s_name.rfind('.');
    if (std::string::npos == u_dot || 0 == u_dot) {
        return s_name;
    }
    return s_name.substr(0, u_dot);
}

std::string extension_lower(const std::string &s_path) {
    const std::string s_name = basename(s_path);
    if (s_name.empty() || ('.' == s_name[0] && 1 == std::count(s_name.begin(), s_name.end(), '.'))) {
        return "";
    }
    const std::size_t u_dot = s_name.rfind('.');
    if (std::string::npos == u_dot) {
        return "";
    }
    return to_lower(s_name.substr(u_dot + 1));
}

std::string expand_user(const std::string &s_path) {
    if (s_path.empty() || '~' != s_path[0]) {
        return s_path;
    }
    if (1 < s_path.size() && '/' != s_path[1]) {
        return s_path;
    }
    const char *s_home = std::getenv("HOME");
    if (nullptr == s_home || '\0' == s_home[0] || '/' != s_home[0]) {
        const struct passwd *p_entry = ::getpwuid(::getuid());
        if (nullptr != p_entry) {
            s_home = p_entry->pw_dir;
        }
    }
    if (nullptr == s_home) {
        return s_path;
    }
    return std::string(s_home) + s_path.substr(1);
}

std::string path_normalize(const std::string &s_path) {
    if (s_path.empty()) {
        return ".";
    }
    const bool b_absolute = '/' == s_path[0];
    std::vector<std::string> o_parts;
    for (const std::string &s_part : split(s_path, '/')) {
        if (s_part.empty() || "." == s_part) {
            continue;
        }
        if (".." == s_part) {
            if (!o_parts.empty() && ".." != o_parts.back()) {
                o_parts.pop_back();
            } else if (!b_absolute) {
                o_parts.push_back(s_part);
            }
            continue;
        }
        o_parts.push_back(s_part);
    }
    std::string s_result = b_absolute ? "/" : "";
    s_result += join(o_parts, "/");
    if (s_result.empty()) {
        return b_absolute ? "/" : ".";
    }
    return s_result;
}

bool path_is_absolute(const std::string &s_path) {
    return !s_path.empty() && '/' == s_path[0];
}

bool path_exists(const std::string &s_path) {
    struct stat o_status;
    return 0 == ::lstat(s_path.c_str(), &o_status);
}

bool path_is_file(const std::string &s_path) {
    struct stat o_status;
    return 0 == ::stat(s_path.c_str(), &o_status) && S_ISREG(o_status.st_mode);
}

bool path_is_dir(const std::string &s_path) {
    struct stat o_status;
    return 0 == ::stat(s_path.c_str(), &o_status) && S_ISDIR(o_status.st_mode);
}

long long path_size(const std::string &s_path) {
    struct stat o_status;
    if (0 != ::stat(s_path.c_str(), &o_status)) {
        return -1;
    }
    return static_cast<long long>(o_status.st_size);
}

std::string read_text_file(const std::string &s_path, bool &b_ok) {
    b_ok = false;
    struct stat o_status;
    if (0 != ::stat(s_path.c_str(), &o_status) || !S_ISREG(o_status.st_mode)) {
        return "";
    }
    try {
        std::ifstream o_stream(s_path, std::ios::binary);
        if (!o_stream) {
            return "";
        }
        std::string s_text((std::istreambuf_iterator<char>(o_stream)),
                           std::istreambuf_iterator<char>());
        b_ok = !o_stream.bad();
        return s_text;
    } catch (...) {
        return "";
    }
}

bool write_text_file(const std::string &s_path, const std::string &s_text) {
    std::ofstream o_stream(s_path, std::ios::binary | std::ios::trunc);
    if (!o_stream) {
        return false;
    }
    o_stream.write(s_text.data(), static_cast<std::streamsize>(s_text.size()));
    return static_cast<bool>(o_stream);
}

static void create_parent_directories(const std::string &s_path) {
    const std::string s_directory = dirname(s_path);
    if (s_directory.empty() || "." == s_directory || "/" == s_directory) {
        return;
    }
    std::string s_partial;
    std::size_t u_at = 0;
    if ('/' == s_directory[0]) {
        s_partial = "/";
        u_at = 1;
    }
    while (u_at <= s_directory.size()) {
        const std::size_t u_slash = s_directory.find('/', u_at);
        const std::string s_part = s_directory.substr(
            u_at, (std::string::npos == u_slash) ? std::string::npos : u_slash - u_at);
        if (!s_part.empty()) {
            if (!s_partial.empty() && '/' != s_partial.back()) {
                s_partial += '/';
            }
            s_partial += s_part;
            ::mkdir(s_partial.c_str(), 0755);
        }
        if (std::string::npos == u_slash) {
            break;
        }
        u_at = u_slash + 1;
    }
}

static bool resolve_write_destination(const std::string &s_requested_path,
                                      std::string &s_path) {
    constexpr int i_maximum_hops = 40;
    s_path = s_requested_path;
    for (int i_hop = 0; i_hop <= i_maximum_hops; ++i_hop) {
        struct stat o_status;
        if (0 != ::lstat(s_path.c_str(), &o_status) || !S_ISLNK(o_status.st_mode)) {
            return true;
        }
        std::vector<char> o_buffer(4096);
        const ssize_t i_count = ::readlink(s_path.c_str(), o_buffer.data(), o_buffer.size());
        if (0 > i_count || static_cast<ssize_t>(o_buffer.size()) <= i_count) {
            return false;
        }
        const std::string s_link(o_buffer.data(), static_cast<std::size_t>(i_count));
        s_path = path_is_absolute(s_link) ? s_link : dirname(s_path) + "/" + s_link;
    }
    return false;
}

bool write_text_atomic(const std::string &s_requested_path, const std::string &s_text,
                       unsigned int u_mode) {
    std::string s_path;
    if (!resolve_write_destination(s_requested_path, s_path)) {
        return false;
    }
    create_parent_directories(s_path);
    std::string s_template =
        dirname(s_path) + "/." + basename(s_path) + ".tmp-XXXXXX";
    std::vector<char> o_template(s_template.begin(), s_template.end());
    o_template.push_back('\0');
    mode_t u_open_mode = static_cast<mode_t>(u_mode);
    if (0644 == u_mode) {
        struct stat o_status;
        if (0 == ::stat(s_path.c_str(), &o_status)) {
            u_open_mode = o_status.st_mode & 0777;
        }
    }
    const int i_fd = ::mkstemp(o_template.data());
    if (0 > i_fd) {
        return false;
    }
    const std::string s_temporary(o_template.data());
    std::size_t u_written = 0;
    while (u_written < s_text.size()) {
        const ssize_t i_count =
            ::write(i_fd, s_text.data() + u_written, s_text.size() - u_written);
        if (0 > i_count) {
            if (EINTR == errno) {
                continue;
            }
            ::close(i_fd);
            ::unlink(s_temporary.c_str());
            return false;
        }
        if (0 == i_count) {
            ::close(i_fd);
            ::unlink(s_temporary.c_str());
            return false;
        }
        u_written += static_cast<std::size_t>(i_count);
    }
    bool b_ok = 0 == ::fsync(i_fd) && 0 == ::fchmod(i_fd, u_open_mode);
    if (0 != ::close(i_fd)) {
        b_ok = false;
    }
    if (!b_ok) {
        ::unlink(s_temporary.c_str());
        return false;
    }
    if (0 != ::rename(s_temporary.c_str(), s_path.c_str())) {
        ::unlink(s_temporary.c_str());
        return false;
    }
    return true;
}

std::vector<std::string> read_lines(const std::string &s_path) {
    std::vector<std::string> o_lines;
    struct stat o_status;
    if (0 != ::stat(s_path.c_str(), &o_status) || !S_ISREG(o_status.st_mode)) {
        return o_lines;
    }
    try {
        std::ifstream o_stream(s_path);
        if (!o_stream) {
            return o_lines;
        }
        std::string s_line;
        while (std::getline(o_stream, s_line)) {
            if (!s_line.empty() && '\r' == s_line.back()) {
                s_line.pop_back();
            }
            o_lines.push_back(s_line);
        }
    } catch (...) {
        o_lines.clear();
    }
    return o_lines;
}

std::string shell_quote(const std::string &s_text) {
    if (s_text.empty()) {
        return "''";
    }
    bool b_safe = true;
    for (const char c : s_text) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || '/' == c || '.' == c ||
              '_' == c || '-' == c || ':' == c || '@' == c || '+' == c || ',' == c ||
              '=' == c || '%' == c)) {
            b_safe = false;
            break;
        }
    }
    if (b_safe) {
        return s_text;
    }
    return "'" + replace_all(s_text, "'", "'\\''") + "'";
}

std::vector<std::string> shell_split(const std::string &s_text) {
    std::vector<std::string> o_parts;
    std::string s_current;
    bool b_have = false;
    char c_quote = 0;
    for (std::size_t u_at = 0; u_at < s_text.size(); ++u_at) {
        const char c = s_text[u_at];
        if (0 != c_quote) {
            if (c == c_quote) {
                c_quote = 0;
                b_have = true;
                continue;
            }
            if ('"' == c_quote && '\\' == c && u_at + 1 < s_text.size()) {
                const char c_next = s_text[u_at + 1];
                if ('"' == c_next || '\\' == c_next || '$' == c_next || '`' == c_next) {
                    ++u_at;
                    s_current.push_back(c_next);
                    b_have = true;
                    continue;
                }
                if ('\n' == c_next) {
                    ++u_at;
                    continue;
                }
                if ('\r' == c_next && u_at + 2 < s_text.size() &&
                    '\n' == s_text[u_at + 2]) {
                    u_at += 2;
                    continue;
                }
            }
            s_current.push_back(c);
            b_have = true;
            continue;
        }
        if ('\'' == c || '"' == c) {
            c_quote = c;
            b_have = true;
            continue;
        }
        if ('\\' == c && u_at + 1 < s_text.size()) {
            ++u_at;
            if ('\r' == s_text[u_at] && u_at + 1 < s_text.size() &&
                '\n' == s_text[u_at + 1]) {
                ++u_at;
                continue;
            }
            if ('\n' != s_text[u_at]) {
                s_current.push_back(s_text[u_at]);
                b_have = true;
            }
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (b_have) {
                o_parts.push_back(s_current);
                s_current.clear();
                b_have = false;
            }
            continue;
        }
        s_current.push_back(c);
        b_have = true;
    }
    if (b_have) {
        o_parts.push_back(s_current);
    }
    return o_parts;
}

std::string html_escape(const std::string &s_text) {
    std::string s_result;
    s_result.reserve(s_text.size());
    for (const char c : s_text) {
        switch (c) {
            case '&':
                s_result += "&amp;";
                break;
            case '<':
                s_result += "&lt;";
                break;
            case '>':
                s_result += "&gt;";
                break;
            case '"':
                s_result += "&quot;";
                break;
            case '\'':
                s_result += "&#39;";
                break;
            default:
                s_result.push_back(c);
                break;
        }
    }
    return s_result;
}

std::string xml_unescape(const std::string &s_text) {
    std::string s_result;
    for (std::size_t u_at = 0; u_at < s_text.size(); ++u_at) {
        if ('&' != s_text[u_at]) {
            s_result.push_back(s_text[u_at]);
            continue;
        }
        const std::size_t u_semicolon = s_text.find(';', u_at + 1);
        if (std::string::npos == u_semicolon) {
            s_result.push_back('&');
            continue;
        }
        const std::string s_entity = s_text.substr(u_at + 1, u_semicolon - u_at - 1);
        bool b_decoded = false;
        if ("amp" == s_entity) {
            s_result.push_back('&');
            b_decoded = true;
        } else if ("lt" == s_entity) {
            s_result.push_back('<');
            b_decoded = true;
        } else if ("gt" == s_entity) {
            s_result.push_back('>');
            b_decoded = true;
        } else if ("quot" == s_entity) {
            s_result.push_back('"');
            b_decoded = true;
        } else if ("apos" == s_entity) {
            s_result.push_back('\'');
            b_decoded = true;
        } else if (!s_entity.empty() && '#' == s_entity[0]) {
            const bool b_hex =
                s_entity.size() > 1 && ('x' == s_entity[1] || 'X' == s_entity[1]);
            const std::string s_digits = s_entity.substr(b_hex ? 2 : 1);
            std::uint32_t u_code = 0;
            bool b_valid = !s_digits.empty();
            for (const char c : s_digits) {
                int i_digit = -1;
                if ('0' <= c && '9' >= c) {
                    i_digit = c - '0';
                } else if (b_hex && 'a' <= c && 'f' >= c) {
                    i_digit = c - 'a' + 10;
                } else if (b_hex && 'A' <= c && 'F' >= c) {
                    i_digit = c - 'A' + 10;
                }
                if (0 > i_digit || i_digit >= (b_hex ? 16 : 10)) {
                    b_valid = false;
                    break;
                }
                const std::uint32_t u_base = b_hex ? 16U : 10U;
                if (u_code > (0x10ffffU - static_cast<std::uint32_t>(i_digit)) / u_base) {
                    b_valid = false;
                    break;
                }
                u_code = u_code * u_base + static_cast<std::uint32_t>(i_digit);
            }
            if (b_valid && 0 != u_code && !(0xd800 <= u_code && 0xe000 > u_code)) {
                if (0x80 > u_code) {
                    s_result.push_back(static_cast<char>(u_code));
                } else if (0x800 > u_code) {
                    s_result.push_back(static_cast<char>(0xc0 | (u_code >> 6)));
                    s_result.push_back(static_cast<char>(0x80 | (u_code & 0x3f)));
                } else if (0x10000 > u_code) {
                    s_result.push_back(static_cast<char>(0xe0 | (u_code >> 12)));
                    s_result.push_back(static_cast<char>(0x80 | ((u_code >> 6) & 0x3f)));
                    s_result.push_back(static_cast<char>(0x80 | (u_code & 0x3f)));
                } else {
                    s_result.push_back(static_cast<char>(0xf0 | (u_code >> 18)));
                    s_result.push_back(static_cast<char>(0x80 | ((u_code >> 12) & 0x3f)));
                    s_result.push_back(static_cast<char>(0x80 | ((u_code >> 6) & 0x3f)));
                    s_result.push_back(static_cast<char>(0x80 | (u_code & 0x3f)));
                }
                b_decoded = true;
            }
        }
        if (b_decoded) {
            u_at = u_semicolon;
        } else {
            s_result.push_back('&');
        }
    }
    return s_result;
}

std::string slugify(const std::string &s_text) {
    const std::string s_lower = to_lower(s_text);
    std::string s_result;
    bool b_dash = false;
    for (const char c : s_lower) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            s_result.push_back(c);
            b_dash = false;
        } else if (!s_result.empty() && !b_dash) {
            s_result.push_back('-');
            b_dash = true;
        }
    }
    while (!s_result.empty() && '-' == s_result.back()) {
        s_result.pop_back();
    }
    return s_result.empty() ? "unknown" : s_result;
}

std::string format_size(long long i_size) {
    if (0 > i_size) {
        return "unknown";
    }
    if (1024 > i_size) {
        return std::to_string(i_size) + " B";
    }
    static const char *const s_units[] = {"KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    double d_value = static_cast<double>(i_size);
    for (const char *s_unit : s_units) {
        d_value /= 1024.0;
        if (1024.0 > d_value) {
            std::ostringstream o_stream;
            o_stream << std::fixed << std::setprecision(1) << d_value << ' ' << s_unit;
            return o_stream.str();
        }
    }
    std::ostringstream o_stream;
    o_stream << std::fixed << std::setprecision(1) << d_value << " EiB";
    return o_stream.str();
}

std::string format_fixed(double d_value, int i_decimals) {
    std::ostringstream o_stream;
    o_stream << std::fixed << std::setprecision(i_decimals) << d_value;
    return o_stream.str();
}

static std::size_t utf8_sequence_length(const std::string &s_text, std::size_t u_at) {
    const unsigned char u_first = static_cast<unsigned char>(s_text[u_at]);
    std::size_t u_length = 1;
    if (0xc0 <= u_first && 0xe0 > u_first) {
        u_length = 2;
    } else if (0xe0 <= u_first && 0xf0 > u_first) {
        u_length = 3;
    } else if (0xf0 <= u_first && 0xf8 > u_first) {
        u_length = 4;
    } else if (0x80 <= u_first) {
        return 1;
    }
    if (s_text.size() - u_at < u_length) {
        return 1;
    }
    for (std::size_t u_index = 1; u_index < u_length; ++u_index) {
        if (0x80 != (static_cast<unsigned char>(s_text[u_at + u_index]) & 0xc0)) {
            return 1;
        }
    }
    return u_length;
}

std::size_t utf8_length(const std::string &s_text) {
    std::size_t u_count = 0;
    std::size_t u_at = 0;
    while (u_at < s_text.size()) {
        u_at += utf8_sequence_length(s_text, u_at);
        ++u_count;
    }
    return u_count;
}

std::string truncate_text(const std::string &s_text, int i_width) {
    std::string s_clean;
    bool b_space = false;
    for (const char c : s_text) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!b_space) {
                s_clean.push_back(' ');
            }
            b_space = true;
        } else {
            s_clean.push_back(c);
            b_space = false;
        }
    }
    s_clean = trim(s_clean);
    if (0 > i_width) {
        return s_clean;
    }
    const std::size_t u_width = static_cast<std::size_t>(i_width);
    if (0 == u_width) {
        return "";
    }
    if (utf8_length(s_clean) <= u_width) {
        return s_clean;
    }
    const std::size_t u_keep = u_width - 1;
    std::size_t u_at = 0;
    std::size_t u_chars = 0;
    while (u_at < s_clean.size() && u_chars < u_keep) {
        u_at += utf8_sequence_length(s_clean, u_at);
        ++u_chars;
    }
    return s_clean.substr(0, u_at) + "…";
}

}  // namespace filetype::util
