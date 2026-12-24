#include "enrich/catalog_enrich.h"

#include "catalog/application_catalog.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <map>
#include <mutex>
#include <regex>
#include <set>
#include <ctime>
#include <stdexcept>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace filetype::enrich {

namespace {

struct fetch_result_o {
    std::string s_text;
    bool b_answered = false;
};

// Only a page or a definite "no such page" is an answer; a transport failure,
// a rate limit, or a server error is worth asking again.
fetch_result_o fetch_url(const std::string &s_url) {
    const util::command_result_o o_result = util::run_command(
        {"curl", "-fsSL", "--max-time", "15", "-A",
         "gnome-filetype-integration/1 (About link check)", s_url});
    fetch_result_o o_fetched;
    if (!o_result.b_started) {
        return o_fetched;
    }
    if (0 == o_result.i_status) {
        o_fetched.b_answered = true;
        if (!o_result.b_output_truncated) {
            o_fetched.s_text = o_result.s_output;
        }
        return o_fetched;
    }
    constexpr int i_curl_http_error = 22;
    o_fetched.b_answered =
        i_curl_http_error == o_result.i_status &&
        (std::string::npos != o_result.s_error.find("error: 404") ||
         std::string::npos != o_result.s_error.find("error: 410"));
    return o_fetched;
}

// A homepage the catalog would reject must not reach the catalog file.
std::string checked_homepage(const std::string &s_url) {
    return catalog::is_http_url(s_url) ? s_url : "";
}

std::string link_homepage(const std::string &s_href) {
    return checked_homepage(util::xml_unescape(s_href));
}

// Embedded page data is JSON, often escaped again inside a script string.
std::string json_homepage(const std::string &s_value) {
    const std::string s_text = util::replace_all(s_value, "\\u0026", "&");
    return checked_homepage(util::replace_all(s_text, "\\", ""));
}

std::string url_quote_all(const std::string &s_text) {
    static const char *const s_hex = "0123456789ABCDEF";
    std::string s_result;
    for (const unsigned char c : s_text) {
        if (std::isalnum(c) || '-' == c || '_' == c || '.' == c || '~' == c) {
            s_result.push_back(static_cast<char>(c));
        } else {
            s_result.push_back('%');
            s_result.push_back(s_hex[(c >> 4) & 0x0f]);
            s_result.push_back(s_hex[c & 0x0f]);
        }
    }
    return s_result;
}

std::string find_first_match(const std::string &s_html, const std::string &s_pattern) {
    try {
        const std::regex o_pattern(s_pattern);
        std::smatch o_match;
        if (std::regex_search(s_html, o_match, o_pattern) && 1u < o_match.size()) {
            return o_match[1].str();
        }
    } catch (...) {
    }
    return "";
}

}  // namespace

std::string extract_debian_homepage(const std::string &s_html) {
    if (s_html.empty()) {
        return "";
    }
    for (const char *s_pattern :
         {"href=\"(https?://[^\"]+)\"[^>]*title=\"upstream web homepage\"",
          "title=\"upstream web homepage\"[^>]*href=\"(https?://[^\"]+)\"",
          "href=\"(https?://[^\"]+)\"[^>]*>homepage</a>",
          "href='(https?://[^']+)'[^>]*title='upstream web homepage'",
          "title='upstream web homepage'[^>]*href='(https?://[^']+)'",
          "href='(https?://[^']+)'[^>]*>homepage</a>"}) {
        const std::string s_candidate = link_homepage(find_first_match(s_html, s_pattern));
        if (!s_candidate.empty() &&
            std::string::npos == s_candidate.find("tracker.debian.org")) {
            return s_candidate;
        }
    }
    return "";
}

std::string extract_flathub_homepage(const std::string &s_html) {
    if (s_html.empty()) {
        return "";
    }
    const std::size_t u_visible = s_html.find("Project Website");
    if (std::string::npos != u_visible) {
        const std::size_t u_start = (4000 < u_visible) ? (u_visible - 4000) : 0;
        const std::string s_prefix = s_html.substr(u_start, u_visible - u_start);
        try {
            const std::regex o_pattern("href=['\"](https?://[^'\"]+)['\"]");
            auto o_begin = std::sregex_iterator(s_prefix.begin(), s_prefix.end(), o_pattern);
            auto o_end = std::sregex_iterator();
            std::string s_last;
            for (auto o_it = o_begin; o_it != o_end; ++o_it) {
                if (1u < o_it->size()) {
                    s_last = (*o_it)[1].str();
                }
            }
            s_last = link_homepage(s_last);
            if (!s_last.empty() && std::string::npos == s_last.find("flathub.org")) {
                return s_last;
            }
        } catch (...) {
        }
    }
    const std::string s_candidate = json_homepage(
        find_first_match(s_html, "\"homepage\\\\*\"\\s*:\\s*\\\\*\"(https?:[^\"]+)\""));
    if (std::string::npos == s_candidate.find("flathub.org")) {
        return s_candidate;
    }
    return "";
}

namespace {

struct progress_c {
    std::mutex o_mutex;
    std::size_t u_total = 0;
    std::size_t u_completed = 0;
    std::size_t u_found = 0;
    std::chrono::steady_clock::time_point o_started = std::chrono::steady_clock::now();
};

void fetch_homepages(const std::vector<std::string> &o_urls, std::size_t u_begin,
                     std::size_t u_end, int i_worker_count, bool b_debian,
                     std::vector<std::string> &o_homepages, std::vector<char> &o_answered,
                     progress_c &o_progress) {
    std::atomic<std::size_t> u_next{u_begin};
    auto worker = [&]() {
        for (;;) {
            const std::size_t u_index = u_next.fetch_add(1);
            if (u_index >= u_end) {
                break;
            }
            const fetch_result_o o_fetched = fetch_url(o_urls[u_index]);
            o_answered[u_index] = o_fetched.b_answered ? 1 : 0;
            o_homepages[u_index] = b_debian ? extract_debian_homepage(o_fetched.s_text)
                                            : extract_flathub_homepage(o_fetched.s_text);
            std::lock_guard<std::mutex> o_progress_lock(o_progress.o_mutex);
            ++o_progress.u_completed;
            if (!o_homepages[u_index].empty()) {
                ++o_progress.u_found;
            }
            const long long i_elapsed = static_cast<long long>(
                std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::steady_clock::now() - o_progress.o_started)
                    .count());
            std::cerr << "catalog-enrich: checked " << o_progress.u_completed << " of "
                      << o_progress.u_total << ", found " << o_progress.u_found << ", failed "
                      << (o_progress.u_completed - o_progress.u_found) << ", elapsed "
                      << i_elapsed << "s\n";
        }
    };
    const std::size_t u_threads =
        std::min(static_cast<std::size_t>(i_worker_count), u_end - u_begin);
    std::vector<std::thread> o_threads;
    o_threads.reserve(u_threads);
    for (std::size_t u_index = 0; u_index < u_threads; ++u_index) {
        o_threads.emplace_back(worker);
    }
    for (std::thread &o_thread : o_threads) {
        o_thread.join();
    }
}

json::value_c load_checks(const std::string &s_state_path) {
    json::value_c o_checks = json::value_c::make_object();
    bool b_ok = false;
    const std::string s_text = util::read_text_file(s_state_path, b_ok);
    if (!b_ok) {
        return o_checks;
    }
    json::value_c o_state;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_state, s_error) || !o_state.is_object()) {
        return o_checks;
    }
    const json::value_c *p_checks = o_state.member("checks");
    if (nullptr != p_checks && p_checks->is_object()) {
        o_checks = *p_checks;
    }
    return o_checks;
}

void save_checks(const std::string &s_state_path, const json::value_c &o_checks) {
    json::value_c o_state = json::value_c::make_object();
    o_state.set_member("version", json::value_c::make_int(1));
    o_state.set_member("checks", o_checks);
    if (!util::write_text_atomic(s_state_path, o_state.to_text() + "\n")) {
        throw std::runtime_error("Could not write the check state " + s_state_path +
                                 ". Pass --state PATH to a writable file. Homepages from "
                                 "earlier batches are kept.");
    }
}

void write_homepages(json::value_c &o_document, const std::string &s_catalog_path,
                     const std::map<std::string, std::string> &o_found) {
    json::value_c o_new_applications = json::value_c::make_array();
    for (json::value_c o_entry : o_document.member("applications")->items()) {
        const std::string s_id = o_entry.string_or("id");
        auto o_found_it = o_found.find(s_id);
        if (o_found_it != o_found.end()) {
            o_entry.set_member("homepage", json::value_c::make_string(o_found_it->second));
        }
        o_new_applications.append_item(o_entry);
    }
    o_document.set_member("applications", o_new_applications);
    unsigned int u_mode = 0644;
    struct stat o_status;
    if (0 == ::stat(s_catalog_path.c_str(), &o_status)) {
        u_mode = static_cast<unsigned int>(o_status.st_mode & 0777);
    }
    if (!util::write_text_atomic(s_catalog_path, o_document.to_text() + "\n", u_mode)) {
        throw std::runtime_error("Could not write the catalog " + s_catalog_path +
                                 ". Check that the file and its directory are writable. The "
                                 "catalog is unchanged; homepages from earlier batches are kept.");
    }
}

}  // namespace

json::value_c enrich_catalog(const std::string &s_catalog_path, bool b_debian,
                             const enrich_options_c &o_options) {
    const int i_workers = o_options.i_workers;
    const bool b_dry_run = o_options.b_dry_run;
    const std::string &s_state_path = o_options.s_state_path;
    const long long i_limit = o_options.i_limit;
    const long long i_older_than = o_options.i_older_than_seconds;
    bool b_ok = false;
    const std::string s_text = util::read_text_file(s_catalog_path, b_ok);
    if (!b_ok) {
        throw std::runtime_error("Could not read the catalog " + s_catalog_path +
                                 ". Check that the file exists and is readable, or pass "
                                 "--catalog PATH to another file.");
    }
    json::value_c o_document;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_document, s_error) || !o_document.is_object()) {
        throw std::runtime_error("Could not read the catalog " + s_catalog_path +
                                 ". The file is not valid JSON: " + s_error +
                                 ". Fix the file, or pass --catalog PATH to another file.");
    }
    const json::value_c *p_entries = o_document.member("applications");
    if (nullptr == p_entries || !p_entries->is_array()) {
        throw std::runtime_error("The catalog " + s_catalog_path +
                                 " has no applications list. Pass --catalog PATH to a catalog "
                                 "file.");
    }
    const char *s_install_key = b_debian ? "apt" : "flatpak";
    const char *s_url_prefix =
        b_debian ? "https://tracker.debian.org/pkg/" : "https://flathub.org/apps/";
    std::vector<const json::value_c *> o_targets;
    std::vector<std::string> o_ids;
    std::vector<std::string> o_urls;
    const std::string s_source_name = b_debian ? "debian" : "flathub";
    const json::value_c o_checks = load_checks(s_state_path);
    const long long i_now = static_cast<long long>(std::time(nullptr));
    for (const json::value_c &o_entry : p_entries->items()) {
        if (0 < i_limit && i_limit <= static_cast<long long>(o_urls.size())) {
            break;
        }
        const json::value_c *p_install = o_entry.member("install");
        if (nullptr == p_install || !p_install->is_object()) {
            continue;
        }
        const std::string s_token = p_install->string_or(s_install_key);
        if (s_token.empty() || !o_entry.string_or("homepage").empty()) {
            continue;
        }
        const json::value_c *p_check =
            o_checks.member(s_source_name + ":" + o_entry.string_or("id"));
        if (nullptr != p_check && p_check->is_object() &&
            i_now - p_check->int_or("checked", 0) < i_older_than) {
            continue;
        }
        o_targets.push_back(&o_entry);
        o_ids.push_back(o_entry.string_or("id"));
        o_urls.push_back(std::string(s_url_prefix) + url_quote_all(s_token));
    }
    int i_worker_count = 0;
    if (!o_urls.empty()) {
        i_worker_count = 1;
        if (0 < i_workers && i_workers < static_cast<int>(o_urls.size())) {
            i_worker_count = i_workers;
        } else if (0 < i_workers) {
            i_worker_count = static_cast<int>(o_urls.size());
        }
    }
    if (!o_urls.empty() && !util::command_exists("curl")) {
        throw std::runtime_error("Could not fetch homepages because curl is not installed. "
                                 "Install curl, then run the command again.");
    }
    constexpr std::size_t u_batch_size = 25;
    std::vector<std::string> o_fetched_homepages(o_urls.size());
    // One char per entry: the workers write neighbours at once, and vector<bool> packs bits.
    std::vector<char> o_answered(o_urls.size(), 0);
    progress_c o_progress;
    o_progress.u_total = o_urls.size();
    const std::size_t u_batches = (o_urls.size() + u_batch_size - 1) / u_batch_size;
    std::map<std::string, std::string> o_found;
    json::value_c o_recorded_checks = o_checks;
    for (std::size_t u_start = 0; u_start < o_urls.size(); u_start += u_batch_size) {
        const std::size_t u_end = std::min(o_urls.size(), u_start + u_batch_size);
        fetch_homepages(o_urls, u_start, u_end, i_worker_count, b_debian, o_fetched_homepages,
                        o_answered, o_progress);
        std::size_t u_batch_found = 0;
        std::size_t u_batch_unreachable = 0;
        const long long i_checked_at = static_cast<long long>(std::time(nullptr));
        for (std::size_t u_index = u_start; u_index < u_end; ++u_index) {
            if (0 == o_answered[u_index]) {
                ++u_batch_unreachable;
                continue;
            }
            const bool b_found = !o_fetched_homepages[u_index].empty();
            json::value_c o_check = json::value_c::make_object();
            o_check.set_member("checked", json::value_c::make_int(i_checked_at));
            o_check.set_member("found", json::value_c::make_boolean(b_found));
            o_recorded_checks.set_member(s_source_name + ":" + o_ids[u_index], o_check);
            if (b_found) {
                o_found[o_ids[u_index]] = o_fetched_homepages[u_index];
                ++u_batch_found;
            }
        }
        if (!b_dry_run) {
            save_checks(s_state_path, o_recorded_checks);
        }
        const bool b_catalog_updated = !b_dry_run && 0 < u_batch_found;
        if (b_catalog_updated) {
            write_homepages(o_document, s_catalog_path, o_found);
        }
        std::cerr << "catalog-enrich: batch " << (u_start / u_batch_size + 1) << " of "
                  << u_batches << " done (" << (u_end - u_start) << " checked, " << u_batch_found
                  << " found";
        if (0 < u_batch_unreachable) {
            std::cerr << ", " << u_batch_unreachable << " unreachable";
        }
        std::cerr << (b_catalog_updated ? ", catalog updated" : "") << ")\n";
    }
    std::vector<std::string> o_failed;
    std::vector<std::string> o_unreachable;
    for (std::size_t u_index = 0; u_index < o_fetched_homepages.size(); ++u_index) {
        if (o_fetched_homepages[u_index].empty()) {
            o_failed.push_back(o_ids[u_index]);
        }
        if (0 == o_answered[u_index]) {
            o_unreachable.push_back(o_ids[u_index]);
        }
    }
    std::sort(o_failed.begin(), o_failed.end());
    std::sort(o_unreachable.begin(), o_unreachable.end());
    json::value_c o_report = json::value_c::make_object();
    o_report.set_member("candidates", json::value_c::make_int(o_targets.size()));
    o_report.set_member("found", json::value_c::make_int(o_found.size()));
    json::value_c o_failed_array = json::value_c::make_array();
    for (const std::string &s_failed : o_failed) {
        o_failed_array.append_item(json::value_c::make_string(s_failed));
    }
    o_report.set_member("failed", o_failed_array);
    json::value_c o_unreachable_array = json::value_c::make_array();
    for (const std::string &s_unreachable : o_unreachable) {
        o_unreachable_array.append_item(json::value_c::make_string(s_unreachable));
    }
    o_report.set_member("unreachable", o_unreachable_array);
    o_report.set_member("dry_run", json::value_c::make_boolean(b_dry_run));
    o_report.set_member("path", json::value_c::make_string(s_catalog_path));
    json::value_c o_homepages = json::value_c::make_object();
    for (const auto &o_pair : o_found) {
        o_homepages.set_member(o_pair.first, json::value_c::make_string(o_pair.second));
    }
    o_report.set_member("homepages", o_homepages);
    return o_report;
}

json::value_c catalog_status(const std::string &s_catalog_path, bool b_debian,
                             const std::string &s_state_path) {
    bool b_ok = false;
    const std::string s_text = util::read_text_file(s_catalog_path, b_ok);
    if (!b_ok) {
        throw std::runtime_error("Could not read the catalog " + s_catalog_path +
                                 ". Check that the file exists and is readable, or pass "
                                 "--catalog PATH to another file.");
    }
    json::value_c o_document;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_document, s_error) || !o_document.is_object()) {
        throw std::runtime_error("Could not read the catalog " + s_catalog_path +
                                 ". The file is not valid JSON: " + s_error +
                                 ". Fix the file, or pass --catalog PATH to another file.");
    }
    const json::value_c *p_entries = o_document.member("applications");
    if (nullptr == p_entries || !p_entries->is_array()) {
        throw std::runtime_error("The catalog " + s_catalog_path +
                                 " has no applications list. Pass --catalog PATH to a catalog "
                                 "file.");
    }
    const long long i_now = static_cast<long long>(std::time(nullptr));
    struct stat o_status;
    const long long i_modified =
        (0 == ::stat(s_catalog_path.c_str(), &o_status)) ? static_cast<long long>(o_status.st_mtime)
                                                         : i_now;
    const char *s_install_key = b_debian ? "apt" : "flatpak";
    const std::string s_source_name = b_debian ? "debian" : "flathub";
    const json::value_c o_checks = load_checks(s_state_path);
    long long i_present = 0;
    long long i_missing = 0;
    long long i_eligible = 0;
    long long i_never = 0;
    long long i_day = 0;
    long long i_week = 0;
    long long i_month = 0;
    long long i_older = 0;
    for (const json::value_c &o_entry : p_entries->items()) {
        if (!o_entry.string_or("homepage").empty()) {
            ++i_present;
            continue;
        }
        ++i_missing;
        const json::value_c *p_install = o_entry.member("install");
        if (nullptr == p_install || !p_install->is_object() ||
            p_install->string_or(s_install_key).empty()) {
            continue;
        }
        ++i_eligible;
        const json::value_c *p_check =
            o_checks.member(s_source_name + ":" + o_entry.string_or("id"));
        if (nullptr == p_check || !p_check->is_object()) {
            ++i_never;
            continue;
        }
        const long long i_age = i_now - p_check->int_or("checked", 0);
        if (i_age < 86400) {
            ++i_day;
        } else if (i_age < 7 * 86400) {
            ++i_week;
        } else if (i_age < 30 * 86400) {
            ++i_month;
        } else {
            ++i_older;
        }
    }
    json::value_c o_source = json::value_c::make_object();
    o_source.set_member("name", json::value_c::make_string(s_source_name));
    o_source.set_member("eligible", json::value_c::make_int(i_eligible));
    o_source.set_member("never_checked", json::value_c::make_int(i_never));
    o_source.set_member("checked_within_day", json::value_c::make_int(i_day));
    o_source.set_member("checked_within_week", json::value_c::make_int(i_week));
    o_source.set_member("checked_within_month", json::value_c::make_int(i_month));
    o_source.set_member("checked_older", json::value_c::make_int(i_older));
    json::value_c o_state = json::value_c::make_object();
    o_state.set_member("path", json::value_c::make_string(s_state_path));
    o_state.set_member("records",
                       json::value_c::make_int(static_cast<long long>(o_checks.members().size())));
    json::value_c o_report = json::value_c::make_object();
    o_report.set_member("path", json::value_c::make_string(s_catalog_path));
    o_report.set_member("bytes", json::value_c::make_int(static_cast<long long>(s_text.size())));
    o_report.set_member("entries", json::value_c::make_int(
                                       static_cast<long long>(p_entries->items().size())));
    o_report.set_member("catalog_age_days",
                        json::value_c::make_int((i_now - i_modified) / 86400));
    o_report.set_member("homepages_present", json::value_c::make_int(i_present));
    o_report.set_member("homepages_missing", json::value_c::make_int(i_missing));
    o_report.set_member("source", o_source);
    o_report.set_member("state", o_state);
    return o_report;
}

}  // namespace filetype::enrich
