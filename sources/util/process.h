#pragma once

#include <map>
#include <string>
#include <vector>

namespace filetype::util {

bool command_exists(const std::string &s_program);
std::string find_in_path(const std::string &s_program);
std::string executable_path();

struct command_result_o {
    bool b_started = false;
    int i_status = -1;
    std::string s_output;
    std::string s_error;
};

command_result_o run_command(const std::vector<std::string> &o_arguments,
                             const std::map<std::string, std::string> &o_extra_environment =
                                 std::map<std::string, std::string>());
bool spawn_detached(const std::vector<std::string> &o_arguments, long long &i_pid,
                    std::string &s_error);

}  // namespace filetype::util
