#pragma once

#include "about/about_links.h"
#include "clues/file_clues.h"
#include "context/project_context.h"
#include "desktop/desktop_application.h"
#include "identify/file_identifier.h"
#include "mime/mime_index.h"
#include "util/json.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace filetype::catalog {

constexpr int CATALOG_SCHEMA = 1;

struct capability_o {
    std::string s_mime;
    std::string s_action;
    std::string s_support;
    std::string s_evidence;
    std::string s_detail;
    std::string s_label;

    const std::string &label() const;
    json::value_c to_json() const;
};

struct catalog_application_o {
    std::string s_id;
    std::string s_name;
    std::string s_purpose;
    std::string s_kind = "gui";
    std::string s_maturity = "unknown";
    int i_popularity = 0;
    std::string s_usefulness = "general";
    std::map<std::string, std::string> o_usefulness_by_category;
    std::string s_scope = "general";
    std::map<std::string, std::vector<std::string>> o_handles;
    std::map<std::string, std::string> o_install;
    std::string s_homepage;
    std::vector<std::string> o_about;
    std::vector<std::string> o_desktop_ids;
    std::string s_binary;
    std::string s_notes;
    std::vector<capability_o> o_capabilities;
    std::vector<std::string> o_roles;

    std::vector<std::string> mime_patterns() const;
    std::vector<std::string> extensions() const;
    std::vector<std::string> categories() const;
    std::vector<std::string> clue_patterns() const;
    std::string role_label() const;
    bool is_auxiliary_for(const std::string &s_category) const;
    std::string usefulness_for(const std::string &s_category) const;
    json::value_c to_json() const;
};

struct catalog_match_o {
    std::shared_ptr<catalog_application_o> p_application;
    int i_match_score = 0;
    std::vector<std::string> o_reasons;

    json::value_c to_json() const;
};

class catalog_error_c : public std::exception {
public:
    explicit catalog_error_c(std::string s_message) : s_message_(std::move(s_message)) {}
    const char *what() const noexcept override { return s_message_.c_str(); }
    const std::string &message() const { return s_message_; }

private:
    std::string s_message_;
};

std::string embedded_catalog_json();
std::vector<std::string> purpose_required_roles(const std::string &s_purpose);
std::vector<std::string> role_consistency_errors(const catalog_application_o &o_application);
bool is_http_url(const std::string &s_url);
bool validate_flatpak_id(const std::string &s_identifier);

class capability_actions_c;

class application_catalog_c {
public:
    static application_catalog_c load(const std::string &s_path = "");
    static application_catalog_c from_document(
        const json::value_c &o_raw, const std::string &s_path = "",
        const capability_actions_c *p_actions = nullptr);

    const std::shared_ptr<catalog_application_o> get(const std::string &s_identifier) const;
    std::vector<std::shared_ptr<catalog_application_o>> search(const std::string &s_query) const;
    std::vector<catalog_match_o> matches(const std::string &s_mime,
                                         const std::string &s_extension = "",
                                         const std::string &s_category = "",
                                         const mime::type_index_c *p_index = nullptr,
                                         bool b_installable_only = false,
                                         const std::vector<clues::clue_o> &o_clues = {},
                                         const std::string &s_intent = "") const;
    json::value_c stats_json() const;
    int application_count() const;
    std::vector<std::string> validate() const;

    std::vector<std::shared_ptr<catalog_application_o>> applications;
    std::string s_path;
    int i_schema = CATALOG_SCHEMA;

private:
    std::map<std::string, std::shared_ptr<catalog_application_o>> o_by_id;
};

struct ranked_application_o {
    std::string s_identifier;
    std::string s_name;
    std::string s_purpose;
    std::string s_kind;
    std::string s_maturity;
    std::optional<int> o_popularity;
    std::string s_usefulness;
    std::string s_scope = "general";
    bool b_installed = false;
    bool b_usable = false;
    std::map<std::string, std::string> o_install;
    std::vector<std::string> o_reasons;
    double d_score = 0.0;
    std::string s_source;
    std::optional<desktop::installed_application_o> o_desktop;
    std::shared_ptr<catalog_application_o> p_catalog;
    std::string s_match_kind;
    std::string s_match_mime;
    int i_match_score = 0;
    std::vector<std::string> o_roles;

    std::string role_label() const;
    std::string desktop_id() const;
    bool terminal() const;
    std::vector<std::string> about_urls() const;
    std::vector<about::about_link_o> about_links() const;
    std::string about_url() const;
    json::value_c to_json() const;
};

struct action_match_o {
    ranked_application_o o_application;
    capability_o o_capability;
};

using action_matches_t = std::vector<action_match_o>;
using action_groups_t = std::map<std::string, action_matches_t>;

struct recommendation_o {
    identify::identification_o o_identification;
    std::vector<ranked_application_o> o_installed;
    std::vector<ranked_application_o> o_available;
    std::optional<ranked_application_o> o_default;
    bool b_unhandled = false;
    std::vector<std::string> o_notes;

    std::vector<ranked_application_o> all() const;
    // Only explicit capabilities for the identified format qualify.
    action_groups_t actions() const;
    json::value_c to_json() const;
};

std::vector<std::string> about_candidates(
    const std::shared_ptr<catalog_application_o> &p_catalog_application,
    const desktop::installed_application_o *p_desktop);
std::vector<std::map<std::string, std::string>> install_commands(
    const catalog_application_o &o_application);
std::vector<std::string> install_argv(const std::map<std::string, std::string> &o_command);
std::vector<std::vector<std::string>> install_argv_steps(
    const std::map<std::string, std::string> &o_command);
std::vector<std::vector<std::vector<std::string>>> install_argv_attempts(
    const std::map<std::string, std::string> &o_command);
std::optional<std::map<std::string, std::string>> preferred_install(
    const catalog_application_o &o_application);
std::vector<std::string> install_change_summary(
    const ranked_application_o &o_application,
    const identify::identification_o *p_identification,
    const desktop::application_index_c &o_installed_before,
    const desktop::application_index_c &o_installed_after, int i_exit_code = 0);
bool is_auxiliary_application(const ranked_application_o &o_application,
                              const std::string &s_category = "");
std::vector<std::pair<std::string, std::vector<ranked_application_o>>>
group_available_applications(const std::vector<ranked_application_o> &o_available,
                             const std::string &s_category = "");
recommendation_o recommend(const identify::identification_o &o_identification,
                           const desktop::application_index_c &o_installed,
                           const application_catalog_c &o_catalog,
                           const mime::type_index_c &o_index,
                           const std::string &s_intent = "");

}  // namespace filetype::catalog
