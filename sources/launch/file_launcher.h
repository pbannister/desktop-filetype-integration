#pragma once

#include "desktop/desktop_application.h"
#include "util/json.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace filetype::launch {

struct launch_result_o {
    bool b_ok = false;
    std::vector<std::string> o_command;
    std::string s_message;
    std::string s_method;

    json::value_c to_json() const;
};

std::optional<std::pair<std::string, std::vector<std::string>>> find_terminal();
std::vector<std::string> app_command(const desktop::installed_application_o &o_application,
                                     const std::string &s_path);
launch_result_o launch_application(const desktop::installed_application_o &o_application,
                                   const std::string &s_path, bool b_dry_run = false,
                                   bool b_prefer_terminal = false);
launch_result_o open_default(const std::string &s_path, bool b_dry_run = false);
launch_result_o reveal_in_file_manager(const std::string &s_path, bool b_dry_run = false);
launch_result_o open_as_text(const std::string &s_path,
                             const desktop::application_index_c *p_installed = nullptr,
                             bool b_dry_run = false);
std::string command_text(const std::vector<std::string> &o_arguments);
std::string handler_exec_path();
std::vector<std::string> split_command(const std::string &s_command);

}  // namespace filetype::launch
