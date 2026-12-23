#include "about/about_links.h"

#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <future>
#include <set>
#include <unistd.h>

namespace filetype::about {

namespace {

std::string today_string() {
    const std::time_t o_now = std::time(nullptr);
    struct tm o_local;
    ::localtime_r(&o_now, &o_local);
    char s_buffer[32];
    std::strftime(s_buffer, sizeof(s_buffer), "%Y-%m-%d", &o_local);
    return s_buffer;
}

std::string now_iso_string() {
    const std::time_t o_now = std::time(nullptr);
    struct tm o_local;
    ::localtime_r(&o_now, &o_local);
    char s_buffer[64];
    std::strftime(s_buffer, sizeof(s_buffer), "%Y-%m-%dT%H:%M:%S%z", &o_local);
    return s_buffer;
}

struct url_parts_o {
    std::string s_scheme;
    std::string s_host;
    std::string s_path;
};

bool host_matches(const std::string &s_host, const std::string &s_domain) {
    return s_host == s_domain ||
           (s_host.size() > s_domain.size() && util::ends_with(s_host, "." + s_domain));
}

bool has_invalid_url_character(const std::string &s_url) {
    for (const char c : s_url) {
        const unsigned char u_byte = static_cast<unsigned char>(c);
        if (0x20 >= u_byte || 0x7f == u_byte) {
            return true;
        }
    }
    return false;
}

url_parts_o parse_url(const std::string &s_url) {
    url_parts_o o_parts;
    const std::size_t u_scheme = s_url.find("://");
    if (std::string::npos == u_scheme) {
        return o_parts;
    }
    o_parts.s_scheme = util::to_lower(s_url.substr(0, u_scheme));
    const std::string s_rest = s_url.substr(u_scheme + 3);
    const std::size_t u_slash = s_rest.find_first_of("/?#");
    const std::string s_authority =
        (std::string::npos == u_slash) ? s_rest : s_rest.substr(0, u_slash);
    o_parts.s_host = util::to_lower(s_authority);
    const std::size_t u_at = o_parts.s_host.rfind('@');
    if (std::string::npos != u_at) {
        o_parts.s_host = o_parts.s_host.substr(u_at + 1);
    }
    if (!o_parts.s_host.empty() && '[' == o_parts.s_host[0]) {
        const std::size_t u_close = o_parts.s_host.find(']');
        if (std::string::npos == u_close || 1 == u_close ||
            (u_close + 1 < o_parts.s_host.size() && ':' != o_parts.s_host[u_close + 1])) {
            o_parts.s_host.clear();
        } else {
            o_parts.s_host = o_parts.s_host.substr(0, u_close + 1);
        }
    } else {
        const std::size_t u_colon = o_parts.s_host.find(':');
        if (std::string::npos != u_colon) {
            o_parts.s_host = o_parts.s_host.substr(0, u_colon);
        }
    }
    if (1 < o_parts.s_host.size() && '.' == o_parts.s_host.back()) {
        o_parts.s_host.pop_back();
    }
    if (std::string::npos != u_slash && '/' == s_rest[u_slash]) {
        o_parts.s_path = s_rest.substr(u_slash);
    }
    return o_parts;
}

std::string probe_via_curl(const std::string &s_url, const std::string &s_method,
                           double d_timeout) {
    const std::string s_curl = util::find_in_path("curl");
    if (s_curl.empty()) {
        return "0\ncurl is not available";
    }
    std::vector<std::string> o_command = {
        s_curl, "-s", "-o", "/dev/null", "-w", "%{http_code}",
        "--max-time", std::to_string(std::max(1, static_cast<int>(d_timeout)))};
    if ("HEAD" == s_method) {
        o_command.push_back("-I");
    } else {
        o_command.push_back("-r");
        o_command.push_back("0-0");
    }
    o_command.push_back("-A");
    o_command.push_back("gnome-filetype-integration/1 (About link check)");
    o_command.push_back(s_url);
    const util::command_result_o o_result = util::run_command(o_command);
    if (!o_result.b_started || 0 != o_result.i_status) {
        if (!o_result.s_error.empty()) {
            return "0\n" + o_result.s_error;
        }
        if (!o_result.b_started) {
            return "0\nrequest failed";
        }
        return "0\ncurl exited " + std::to_string(o_result.i_status);
    }
    if (o_result.b_output_truncated) {
        return "0\nresponse was too large";
    }
    return util::trim(o_result.s_output) + "\n";
}

probe_result_o probe_internal(const std::string &s_url, double d_timeout) {
    probe_result_o o_result;
    o_result.s_url = s_url;
    const url_parts_o o_parts = parse_url(s_url);
    if (("http" != o_parts.s_scheme && "https" != o_parts.s_scheme) || o_parts.s_host.empty() ||
        has_invalid_url_character(s_url)) {
        o_result.s_error = "not an HTTP(S) URL";
        return o_result;
    }
    int i_status = 0;
    std::string s_message;
    auto parse_response = [&i_status, &s_message](const std::string &s_response) {
        const std::size_t u_newline = s_response.find('\n');
        if (std::string::npos == u_newline) {
            i_status = 0;
            s_message.clear();
            return;
        }
        try {
            i_status = std::stoi(s_response.substr(0, u_newline));
        } catch (...) {
            i_status = 0;
        }
        s_message = util::trim(s_response.substr(u_newline + 1));
    };
    std::string s_response = probe_via_curl(s_url, "HEAD", d_timeout);
    parse_response(s_response);
    bool b_ok = 200 <= i_status && 400 > i_status;
    if (!b_ok && (400 == i_status || 403 == i_status || 405 == i_status || 501 == i_status ||
                  (0 == i_status && s_message.empty()))) {
        s_response = probe_via_curl(s_url, "GET", d_timeout);
        parse_response(s_response);
        b_ok = 200 <= i_status && 400 > i_status;
    }
    o_result.b_ok = b_ok;
    o_result.i_status = i_status;
    if (!b_ok) {
        o_result.s_error = (0 == i_status && !s_message.empty())
                               ? s_message
                               : ("HTTP status " + std::to_string(i_status));
    }
    return o_result;
}

}  // namespace

json::value_c about_link_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("url", json::value_c::make_string(s_url));
    o_value.set_member("category", json::value_c::make_string(s_category));
    o_value.set_member("label", json::value_c::make_string(s_label));
    return o_value;
}

json::value_c probe_result_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("url", json::value_c::make_string(s_url));
    o_value.set_member("ok", json::value_c::make_boolean(b_ok));
    o_value.set_member("status", json::value_c::make_int(i_status));
    o_value.set_member("error", json::value_c::make_string(s_error));
    o_value.set_member("from_cache", json::value_c::make_boolean(b_from_cache));
    o_value.set_member("checked_today", json::value_c::make_boolean(b_checked_today));
    return o_value;
}

std::string category_for_url(const std::string &s_url) {
    const std::string s_host = parse_url(s_url).s_host;
    if (util::ends_with(s_host, ".github.io") || util::ends_with(s_host, ".gitlab.io") ||
        std::string::npos != s_host.find(".pages.gitlab.")) {
        return "Project";
    }
    if ((util::starts_with(s_host, "gitlab.") &&
         !util::starts_with(s_host, "gitlab.com.")) ||
        host_matches(s_host, "github.com") || host_matches(s_host, "gitlab.com") ||
        host_matches(s_host, "bitbucket.org") || host_matches(s_host, "codeberg.org") ||
        host_matches(s_host, "git.sr.ht")) {
        return "Repository";
    }
    if (util::starts_with(s_host, "docs.") || util::starts_with(s_host, "wiki.") ||
        host_matches(s_host, "readthedocs.io") || host_matches(s_host, "readthedocs.org")) {
        return "Documentation";
    }
    if (host_matches(s_host, "wikipedia.org")) {
        return "Reference";
    }
    if (host_matches(s_host, "reddit.com") || host_matches(s_host, "discourse.org") ||
        util::starts_with(s_host, "forum.") || std::string::npos != s_host.find(".forum.")) {
        return "Community";
    }
    if (host_matches(s_host, "flathub.org") || host_matches(s_host, "snapcraft.io")) {
        return "Store";
    }
    for (const char *s_domain : {"tracker.debian.org", "sources.debian.org", "launchpad.net",
                                 "repology.org", "packages.ubuntu.com", "packages.debian.org"}) {
        if (host_matches(s_host, s_domain)) {
            return "Package";
        }
    }
    return "Project";
}

std::string link_label(const std::string &s_url) {
    const url_parts_o o_parts = parse_url(s_url);
    std::string s_host = o_parts.s_host;
    if (util::starts_with(s_host, "www.")) {
        s_host = s_host.substr(4);
    }
    std::string s_path = o_parts.s_path;
    const std::size_t u_end = s_path.find_first_of("?#");
    if (std::string::npos != u_end) {
        s_path = s_path.substr(0, u_end);
    }
    while (!s_path.empty() && '/' == s_path.back()) {
        s_path.pop_back();
    }
    if (!s_path.empty()) {
        return s_host + s_path;
    }
    return s_host.empty() ? s_url : s_host;
}

std::vector<std::pair<std::string, std::vector<about_link_o>>> group_links(
    const std::vector<about_link_o> &o_links) {
    static const std::vector<std::string> CATEGORY_ORDER = {
        "Project", "Repository", "Documentation", "Reference", "Community", "Store", "Package"};
    std::map<std::string, std::vector<about_link_o>> o_groups;
    for (const about_link_o &o_link : o_links) {
        o_groups[o_link.s_category].push_back(o_link);
    }
    std::vector<std::pair<std::string, std::vector<about_link_o>>> o_result;
    for (const std::string &s_category : CATEGORY_ORDER) {
        auto o_found = o_groups.find(s_category);
        if (o_found != o_groups.end()) {
            o_result.emplace_back(s_category, o_found->second);
        }
    }
    for (const auto &o_group : o_groups) {
        if (std::find(CATEGORY_ORDER.begin(), CATEGORY_ORDER.end(), o_group.first) ==
            CATEGORY_ORDER.end()) {
            o_result.push_back(o_group);
        }
    }
    return o_result;
}

std::string state_path() {
    return paths::about_history_path();
}

json::value_c load_history() {
    json::value_c o_history = json::value_c::make_object();
    o_history.set_member("version", json::value_c::make_int(1));
    o_history.set_member("sites", json::value_c::make_object());
    bool b_ok = false;
    const std::string s_text = util::read_text_file(state_path(), b_ok);
    if (!b_ok) {
        return o_history;
    }
    json::value_c o_raw;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_raw, s_error) || !o_raw.is_object()) {
        return o_history;
    }
    const json::value_c *p_sites = o_raw.member("sites");
    if (nullptr == p_sites || !p_sites->is_object()) {
        return o_history;
    }
    o_history.set_member("sites", *p_sites);
    return o_history;
}

bool save_history(const json::value_c &o_history) {
    return util::write_text_atomic(state_path(), o_history.to_text() + "\n");
}

std::vector<json::value_c> history_entries() {
    const json::value_c o_history = load_history();
    std::vector<json::value_c> o_entries;
    const json::value_c *p_sites = o_history.member("sites");
    if (nullptr == p_sites || !p_sites->is_object()) {
        return o_entries;
    }
    for (const auto &o_member : p_sites->members()) {
        if (!o_member.second.is_object()) {
            continue;
        }
        json::value_c o_entry = json::value_c::make_object();
        o_entry.set_member("url", json::value_c::make_string(o_member.first));
        o_entry.set_member("last_checked",
                           json::value_c::make_string(o_member.second.string_or("last_checked")));
        o_entry.set_member("checked_at",
                           json::value_c::make_string(o_member.second.string_or("checked_at")));
        o_entry.set_member("ok", json::value_c::make_boolean(o_member.second.boolean_or("ok", false)));
        o_entry.set_member("status", json::value_c::make_int(o_member.second.int_or("status", 0)));
        o_entry.set_member("error",
                           json::value_c::make_string(o_member.second.string_or("error")));
        o_entries.push_back(o_entry);
    }
    std::sort(o_entries.begin(), o_entries.end(),
              [](const json::value_c &o_left, const json::value_c &o_right) {
                  return o_left.string_or("checked_at") > o_right.string_or("checked_at");
              });
    return o_entries;
}

probe_result_o probe_url(const std::string &s_url, double d_timeout, bool b_use_cache) {
    if (b_use_cache) {
        const json::value_c o_history = load_history();
        const json::value_c *p_sites = o_history.member("sites");
        const json::value_c *p_record =
            (nullptr != p_sites && p_sites->is_object()) ? p_sites->member(s_url) : nullptr;
        if (nullptr != p_record && p_record->is_object() &&
            p_record->string_or("last_checked") == today_string()) {
            probe_result_o o_cached;
            o_cached.s_url = s_url;
            o_cached.b_ok = p_record->boolean_or("ok", false);
            o_cached.i_status = static_cast<int>(p_record->int_or("status", 0));
            o_cached.s_error = p_record->string_or("error");
            o_cached.b_from_cache = true;
            o_cached.b_checked_today = true;
            return o_cached;
        }
    }
    probe_result_o o_result = probe_internal(s_url, d_timeout);
    o_result.b_checked_today = true;
    if ("not an HTTP(S) URL" != o_result.s_error) {
        json::value_c o_history = load_history();
        const json::value_c *p_sites = o_history.member("sites");
        json::value_c o_sites = (nullptr != p_sites && p_sites->is_object())
                                    ? *p_sites
                                    : json::value_c::make_object();
        json::value_c o_record = json::value_c::make_object();
        o_record.set_member("last_checked", json::value_c::make_string(today_string()));
        o_record.set_member("checked_at", json::value_c::make_string(now_iso_string()));
        o_record.set_member("ok", json::value_c::make_boolean(o_result.b_ok));
        o_record.set_member("status", json::value_c::make_int(o_result.i_status));
        o_record.set_member("error", json::value_c::make_string(o_result.s_error));
        o_sites.set_member(s_url, o_record);
        o_history.set_member("sites", o_sites);
        save_history(o_history);
    }
    return o_result;
}

std::map<std::string, probe_result_o> check_about_urls(
    const std::vector<std::string> &o_urls, double d_timeout,
    const std::function<void(const probe_result_o &)> &fn_on_result, bool b_force) {
    json::value_c o_history = load_history();
    const json::value_c *p_sites_const = o_history.member("sites");
    json::value_c o_sites = (nullptr != p_sites_const) ? *p_sites_const : json::value_c::make_object();
    const std::string s_today = today_string();
    std::map<std::string, probe_result_o> o_results;
    std::vector<std::string> o_pending;
    std::vector<std::string> o_unique;
    for (const std::string &s_url : o_urls) {
        if (std::find(o_unique.begin(), o_unique.end(), s_url) == o_unique.end()) {
            o_unique.push_back(s_url);
        }
    }
    for (const std::string &s_url : o_unique) {
        const json::value_c *p_record = o_sites.member(s_url);
        if (!b_force && nullptr != p_record && p_record->is_object() &&
            p_record->string_or("last_checked") == s_today) {
            probe_result_o o_result;
            o_result.s_url = s_url;
            o_result.b_ok = p_record->boolean_or("ok", false);
            o_result.i_status = static_cast<int>(p_record->int_or("status", 0));
            o_result.s_error = p_record->string_or("error");
            o_result.b_from_cache = true;
            o_result.b_checked_today = true;
            o_results[s_url] = o_result;
            if (fn_on_result) {
                fn_on_result(o_result);
            }
        } else {
            o_pending.push_back(s_url);
        }
    }
    std::vector<std::future<probe_result_o>> o_futures;
    for (const std::string &s_url : o_pending) {
        o_futures.push_back(std::async(std::launch::async, [s_url, d_timeout]() {
            probe_result_o o_result = probe_internal(s_url, d_timeout);
            o_result.b_checked_today = true;
            return o_result;
        }));
    }
    for (std::size_t u_index = 0; u_index < o_pending.size(); ++u_index) {
        probe_result_o o_result = o_futures[u_index].get();
        const std::string &s_url = o_pending[u_index];
        o_results[s_url] = o_result;
        if ("not an HTTP(S) URL" != o_result.s_error) {
            json::value_c o_history_now = load_history();
            const json::value_c *p_now = o_history_now.member("sites");
            json::value_c o_now_sites =
                (nullptr != p_now) ? *p_now : json::value_c::make_object();
            json::value_c o_record = json::value_c::make_object();
            o_record.set_member("last_checked", json::value_c::make_string(s_today));
            o_record.set_member("checked_at", json::value_c::make_string(now_iso_string()));
            o_record.set_member("ok", json::value_c::make_boolean(o_result.b_ok));
            o_record.set_member("status", json::value_c::make_int(o_result.i_status));
            o_record.set_member("error", json::value_c::make_string(o_result.s_error));
            o_now_sites.set_member(s_url, o_record);
            o_history_now.set_member("sites", o_now_sites);
            save_history(o_history_now);
        }
        if (fn_on_result) {
            fn_on_result(o_result);
        }
    }
    return o_results;
}

std::string find_first_available(const std::vector<std::string> &o_urls, double d_timeout) {
    std::set<std::string> o_seen;
    for (const std::string &s_url : o_urls) {
        if (s_url.empty() || !o_seen.insert(s_url).second) {
            continue;
        }
        if (probe_url(s_url, d_timeout).b_ok) {
            return s_url;
        }
    }
    return "";
}

bool open_uri(const std::string &s_url) {
    if (s_url.empty()) {
        return false;
    }
    long long i_pid = 0;
    std::string s_error;
    const std::string s_xdg_open = util::find_in_path("xdg-open");
    if (!s_xdg_open.empty() &&
        util::spawn_detached({s_xdg_open, s_url}, i_pid, s_error)) {
        return true;
    }
    const std::string s_gio = util::find_in_path("gio");
    if (!s_gio.empty() && util::spawn_detached({s_gio, "open", s_url}, i_pid, s_error)) {
        return true;
    }
    return false;
}

}  // namespace filetype::about
