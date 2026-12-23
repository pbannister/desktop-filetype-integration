#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace filetype::util {

bool command_exists(const std::string &s_program);
std::string find_in_path(const std::string &s_program);
std::string executable_path();

constexpr std::size_t command_output_limit_bytes = 16 * 1024 * 1024;

struct command_result_o {
    bool b_started = false;
    int i_status = -1;
    bool b_output_truncated = false;
    bool b_timed_out = false;
    std::string s_output;
    std::string s_error;
};

command_result_o run_command(const std::vector<std::string> &o_arguments,
                             const std::map<std::string, std::string> &o_extra_environment =
                                 std::map<std::string, std::string>(),
                             int i_timeout_seconds = 0);
bool spawn_detached(const std::vector<std::string> &o_arguments, long long &i_pid,
                    std::string &s_error);

}  // namespace filetype::util
