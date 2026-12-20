#pragma once

#include "util/json.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace filetype::about {

struct about_link_o {
    std::string s_url;
    std::string s_category;
    std::string s_label;

    json::value_c to_json() const;
};

struct probe_result_o {
    std::string s_url;
    bool b_ok = false;
    int i_status = 0;
    std::string s_error;
    bool b_from_cache = false;
    bool b_checked_today = false;

    json::value_c to_json() const;
};

std::string category_for_url(const std::string &s_url);
std::string link_label(const std::string &s_url);
std::vector<std::pair<std::string, std::vector<about_link_o>>> group_links(
    const std::vector<about_link_o> &o_links);
std::string state_path();
json::value_c load_history();
void save_history(const json::value_c &o_history);
std::vector<json::value_c> history_entries();

probe_result_o probe_url(const std::string &s_url, double d_timeout = 4.0,
                         bool b_use_cache = true);
std::map<std::string, probe_result_o> check_about_urls(
    const std::vector<std::string> &o_urls, double d_timeout = 4.0,
    const std::function<void(const probe_result_o &)> &fn_on_result = nullptr,
    bool b_force = false);
std::string find_first_available(const std::vector<std::string> &o_urls,
                                 double d_timeout = 4.0);
bool open_uri(const std::string &s_url);

}  // namespace filetype::about
