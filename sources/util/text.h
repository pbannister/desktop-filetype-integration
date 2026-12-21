#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace filetype::util {

std::string trim(const std::string &s_text);
std::string strip_utf8_bom(const std::string &s_text);
std::string to_lower(const std::string &s_text);
std::string to_upper(const std::string &s_text);
bool starts_with(const std::string &s_text, const std::string &s_prefix);
bool ends_with(const std::string &s_text, const std::string &s_suffix);
std::vector<std::string> split(const std::string &s_text, char c_separator);
std::vector<std::string> split_whitespace(const std::string &s_text);
std::string join(const std::vector<std::string> &o_items, const std::string &s_separator);
std::string replace_all(const std::string &s_text, const std::string &s_from,
                        const std::string &s_to);
std::string basename(const std::string &s_path);
std::string dirname(const std::string &s_path);
std::string stem(const std::string &s_path);
std::string extension_lower(const std::string &s_path);
std::string expand_user(const std::string &s_path);
std::string path_normalize(const std::string &s_path);
bool path_is_absolute(const std::string &s_path);
bool path_exists(const std::string &s_path);
bool path_is_file(const std::string &s_path);
bool path_is_dir(const std::string &s_path);
long long path_size(const std::string &s_path);
std::string read_text_file(const std::string &s_path, bool &b_ok);
bool write_text_file(const std::string &s_path, const std::string &s_text);
bool write_text_atomic(const std::string &s_path, const std::string &s_text,
                       unsigned int u_mode = 0644);
std::vector<std::string> read_lines(const std::string &s_path);
std::string shell_quote(const std::string &s_text);
std::vector<std::string> shell_split(const std::string &s_text);
std::string html_escape(const std::string &s_text);
std::string xml_unescape(const std::string &s_text);
std::string slugify(const std::string &s_text);
std::string format_size(long long i_size);
std::string format_fixed(double d_value, int i_decimals);
std::size_t utf8_length(const std::string &s_text);
std::string truncate_text(const std::string &s_text, int i_width);

}  // namespace filetype::util
