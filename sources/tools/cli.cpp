#include "catalog/application_catalog.h"
#include "catalog/capability_actions.h"
#include "catalog/capability_evidence.h"
#include "catalog/capability_verify.h"
#include "desktop/desktop_application.h"
#include "discovery/local_capabilities.h"
#include "enrich/catalog_enrich.h"
#include "identify/file_identifier.h"
#include "inspect/pdf_inspector.h"
#include "integration/desktop_integration.h"
#include "launch/file_launcher.h"
#include "mime/mime_index.h"
#include "tools/gtk_chooser.h"
#include "util/json.h"
#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"
#include "version/version.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <dirent.h>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#undef EXIT_FAILURE
#undef EXIT_SUCCESS

namespace filetype::tools {

namespace {

constexpr int SCHEMA_VERSION = 1;
constexpr int EXIT_OK = 0;
constexpr int EXIT_FAILURE = 1;
constexpr int EXIT_USAGE = 2;
constexpr int EXIT_NOT_INSTALLED = 3;
constexpr int EXIT_NEEDS_ATTENTION = 4;

struct cli_context_o {
    mime::type_index_c o_index;
    desktop::application_index_c o_installed;
    catalog::application_catalog_c o_catalog;
};

std::string pad_right(const std::string &s_value, int i_width) {
    const std::string s_truncated = util::truncate_text(s_value, i_width);
    std::string s_result = s_truncated;
    const std::size_t u_target = static_cast<std::size_t>(std::max(0, i_width));
    const std::size_t u_length = util::utf8_length(s_result);
    if (u_length < u_target) {
        s_result.append(u_target - u_length, ' ');
    }
    return s_result;
}

std::string table_text(const std::vector<std::string> &o_headers,
                       const std::vector<std::vector<std::string>> &o_rows,
                       const std::vector<int> &o_widths) {
    std::vector<int> o_actual_widths = o_widths;
    if (o_actual_widths.empty()) {
        for (std::size_t u_column = 0; u_column < o_headers.size(); ++u_column) {
            std::size_t u_width = o_headers[u_column].size();
            for (const auto &o_row : o_rows) {
                if (u_column < o_row.size()) {
                    u_width = std::max(u_width, o_row[u_column].size());
                }
            }
            o_actual_widths.push_back(static_cast<int>(u_width));
        }
    }
    std::string s_result;
    for (std::size_t u_column = 0; u_column < o_headers.size(); ++u_column) {
        if (0 < u_column) {
            s_result += "  ";
        }
        s_result += pad_right(o_headers[u_column], o_actual_widths[u_column]);
    }
    s_result += "\n";
    for (std::size_t u_column = 0; u_column < o_headers.size(); ++u_column) {
        if (0 < u_column) {
            s_result += "  ";
        }
        if (0 < o_actual_widths[u_column]) {
            s_result.append(static_cast<std::size_t>(o_actual_widths[u_column]), '-');
        }
    }
    for (const auto &o_row : o_rows) {
        s_result += "\n";
        for (std::size_t u_column = 0; u_column < o_headers.size(); ++u_column) {
            if (0 < u_column) {
                s_result += "  ";
            }
            s_result += pad_right(u_column < o_row.size() ? o_row[u_column] : "",
                                  o_actual_widths[u_column]);
        }
    }
    s_result += "\n";
    return s_result;
}

void print_json_document(const json::value_c &o_document) {
    json::value_c o_wrapped = json::value_c::make_object();
    o_wrapped.set_member("schema", json::value_c::make_int(SCHEMA_VERSION));
    for (const auto &o_member : o_document.members()) {
        o_wrapped.set_member(o_member.first, o_member.second);
    }
    std::cout << o_wrapped.to_text() << '\n';
}

std::vector<std::string> app_line(const catalog::ranked_application_o &o_application) {
    std::string s_status = o_application.b_installed ? "installed" : "available";
    if (o_application.b_installed && !o_application.b_usable) {
        s_status = "installed?";
    } else if (o_application.b_installed && "default" == o_application.s_match_kind) {
        s_status = "default";
    }
    const std::string s_popularity =
        o_application.o_popularity ? std::to_string(*o_application.o_popularity) : "?";
    return {s_status, o_application.s_name, o_application.s_maturity, s_popularity,
            o_application.role_label(), o_application.s_usefulness, o_application.s_purpose};
}

void print_application_why(const catalog::ranked_application_o &o_application) {
    std::size_t u_count = 0;
    for (const std::string &s_reason : o_application.o_reasons) {
        if (s_reason.empty()) {
            continue;
        }
        std::cout << "  Why: " << o_application.s_name << ": " << s_reason << "\n";
        ++u_count;
        if (2 <= u_count) {
            break;
        }
    }
}

void print_recommendation(const catalog::recommendation_o &o_recommendation,
                          bool b_show_available) {
    const identify::identification_o &o_id = o_recommendation.o_identification;
    std::cout << o_id.s_path << "\n";
    std::cout << "  Type:       " << o_id.s_description << " (" << o_id.s_mime << ")\n";
    std::cout << "  Category:   " << o_id.s_category_label << "\n";
    std::cout << "  Confidence: " << o_id.confidence_label() << " ("
              << util::format_fixed(o_id.d_confidence, 2) << ") via " << o_id.s_source
              << "\n";
    std::cout << "  Size:       " << util::format_size(o_id.i_size) << "\n";
    if (!o_id.o_magic.s_mime.empty()) {
        std::cout << "  libmagic:   " << o_id.o_magic.s_mime;
        if (!o_id.o_magic.s_encoding.empty()) {
            std::cout << " / " << o_id.o_magic.s_encoding;
        }
        std::cout << "\n";
    }
    if (!o_id.o_extension.s_mime.empty() && !o_id.o_extension.s_suffix.empty()) {
        std::cout << "  Name:       ." << o_id.o_extension.s_suffix << " -> "
                  << o_id.o_extension.s_mime << "\n";
    } else if (!o_id.o_extension.s_mime.empty()) {
        std::cout << "  Name:       " << o_id.o_extension.s_mime << "\n";
    } else if (!o_id.o_extension.s_suffix.empty()) {
        std::cout << "  Name:       ." << o_id.o_extension.s_suffix
                  << " is not a known extension\n";
    } else {
        std::cout << "  Name:       no extension\n";
    }
    if (o_id.b_has_conflict) {
        std::cout << "  Conflict:   " << o_id.o_conflict.s_explanation << "\n";
    }
    std::cout << "  Default:    "
              << (o_recommendation.o_default ? o_recommendation.o_default->s_name : "none")
              << "\n";
    if (o_recommendation.b_unhandled) {
        std::cout << "  Attention:  no installed application can open this file.\n";
    }
    std::cout << "\n";
    if (!o_recommendation.o_installed.empty()) {
        std::vector<std::vector<std::string>> o_rows;
        for (const auto &o_application : o_recommendation.o_installed) {
            o_rows.push_back(app_line(o_application));
        }
        std::cout << "Installed applications\n";
        std::cout << table_text({"Status", "Application", "Maturity", "Popularity", "Role",
                                 "Usefulness", "Purpose"},
                                o_rows, {11, 28, 10, 10, 12, 12, 58});
        for (const auto &o_application : o_recommendation.o_installed) {
            print_application_why(o_application);
        }
    } else {
        std::cout << "Installed applications: none\n";
    }
    if (b_show_available) {
        std::cout << "\n";
        if (!o_recommendation.o_available.empty()) {
            std::vector<std::vector<std::string>> o_rows;
            for (const auto &o_application : o_recommendation.o_available) {
                o_rows.push_back(app_line(o_application));
            }
            std::cout << "Applications worth installing\n";
            std::cout << table_text(
                {"Status", "Application", "Maturity", "Popularity", "Role", "Usefulness",
                 "Purpose"},
                o_rows, {11, 28, 10, 10, 12, 12, 58});
            for (const auto &o_application : o_recommendation.o_available) {
                print_application_why(o_application);
            }
        } else {
            std::cout << "Applications worth installing: no catalog suggestion\n";
        }
    }
    if (!o_recommendation.o_notes.empty()) {
        std::cout << "\n";
        for (const std::string &s_note : o_recommendation.o_notes) {
            if (!s_note.empty()) {
                std::cout << "Note: " << s_note << "\n";
            }
        }
    }
}

bool parse_flag(const std::vector<std::string> &o_arguments, const std::string &s_flag) {
    for (const std::string &s_argument : o_arguments) {
        if ("--" == s_argument) {
            break;
        }
        if (s_flag == s_argument) {
            return true;
        }
    }
    return false;
}

std::string option_value(const std::vector<std::string> &o_arguments,
                         const std::string &s_option, bool &b_present,
                         bool *p_inline = nullptr) {
    b_present = false;
    if (nullptr != p_inline) {
        *p_inline = false;
    }
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if ("--" == s_argument) {
            break;
        }
        if (s_argument == s_option) {
            if (u_index + 1 < o_arguments.size()) {
                b_present = true;
                return o_arguments[u_index + 1];
            }
            b_present = true;
            return "";
        }
        if (util::starts_with(s_argument, s_option + "=")) {
            b_present = true;
            if (nullptr != p_inline) {
                *p_inline = true;
            }
            return s_argument.substr(s_option.size() + 1);
        }
    }
    return "";
}

bool parse_int_option(const std::vector<std::string> &o_arguments, const std::string &s_option,
                      long long &i_value, bool &b_present) {
    bool b_found = false;
    const std::string s_raw = option_value(o_arguments, s_option, b_found);
    b_present = b_found;
    if (!b_found) {
        return true;
    }
    try {
        std::size_t u_used = 0;
        i_value = std::stoll(s_raw, &u_used);
        return u_used == s_raw.size();
    } catch (...) {
        return false;
    }
}

struct command_options_o {
    std::set<std::string> o_flags;
    std::set<std::string> o_values;
    const char *p_operand_error = nullptr;
};

const std::map<std::string, command_options_o> COMMAND_OPTIONS = {
    {"identify", {{"--json", "--apps", "--no-apps"}, {"--intent"}}},
    {"apps", {{"--json", "--installed-only", "--actions"},
              {"--mime", "--intent", "--action", "--compare"}}},
    {"inspect", {{"--json"}, {"--max-pages", "--max-bytes"}}},
    {"capabilities", {{"--json", "--refresh", "--write-results"},
                      {"--mime", "--results", "--fixtures", "--expectations"}}},
    {"open", {{"--json", "--default", "--print"}, {"--app"}}},
    {"choose", {{"--json", "--self-test"}, {}}},
    {"handle", {{"--json", "--self-test"}, {}}},
    {"scan",
     {{"--json", "--unhandled-only", "--include-hidden", "--fail-on-unhandled"},
      {"--depth", "--limit"}}},
    {"handler", {{"--json", "--dry-run", "--no-defaults", "--no-nautilus"}, {}}},
    {"catalog",
     {{"--json", "--missing-evidence"},
      {"--application", "--mime", "--action", "--as-of", "--review-days"}}},
    {"catalog-enrich",
     {{"--json", "--dry-run", "--no-limit", "--status", "--help", "-h"},
      {"--source", "--catalog", "--workers", "--limit", "--older-than", "--state"},
      "Pass --catalog PATH to select a catalog. Put all options before --."}},
    {"catalog-export", {{"--json", "--fail-on-missing"}, {},
                        "Run filetype catalog-export without a target."}},
    {"about-history",
     {{"--json", "--clear"},
      {"--limit"},
      "History unchanged. Run filetype about-history to list entries."}},
    {"types",
     {{"--json"},
      {"--mime", "--ext", "--extension", "--limit"},
      "Pass --ext txt or --mime text/plain."}},
    {"doctor", {{"--json"}, {}, "Run filetype doctor without a target."}},
    {"version", {{"--json"}, {}, "Run filetype version without a target."}}};

// Reject what the option parsers would silently ignore: a mistyped --dry-run
// must not perform the real operation.
bool options_are_known(const std::string &s_command,
                       const std::vector<std::string> &o_arguments) {
    const command_options_o &o_options = COMMAND_OPTIONS.at(s_command);
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done && "--" == s_argument) {
            b_options_done = true;
            continue;
        }
        if (b_options_done || s_argument.size() < 2 || '-' != s_argument[0]) {
            if (nullptr != o_options.p_operand_error) {
                std::cerr << "filetype " << s_command << ": unexpected argument '" << s_argument
                          << "'. " << o_options.p_operand_error << "\n";
                return false;
            }
            continue;
        }
        if (0 < o_options.o_flags.count(s_argument)) {
            continue;
        }
        const std::size_t u_equals = s_argument.find('=');
        if (0 < o_options.o_values.count(s_argument.substr(0, u_equals))) {
            if (std::string::npos == u_equals) {
                ++u_index;
            }
            continue;
        }
        std::cerr << "filetype " << s_command << ": unknown option " << s_argument << "\n";
        return false;
    }
    return true;
}

std::string missing_reason(const identify::identification_o &o_identification) {
    return "permission denied" == o_identification.o_magic.s_error ? "permission denied"
                                                                   : "no such file";
}

bool parse_intent_option(const std::vector<std::string> &o_arguments, const std::string &s_command,
                         std::string &s_intent) {
    bool b_present = false;
    s_intent = option_value(o_arguments, "--intent", b_present);
    if (!b_present) {
        return true;
    }
    const catalog::capability_actions_c o_actions = catalog::capability_actions_c::load();
    if (!o_actions.has_intent(s_intent)) {
        std::string s_choices;
        const std::vector<std::string> o_intents = o_actions.intent_ids();
        for (std::size_t u_index = 0; u_index < o_intents.size(); ++u_index) {
            if (0 < u_index) {
                s_choices += (u_index + 1 == o_intents.size()) ? ", or " : ", ";
            }
            s_choices += o_intents[u_index];
        }
        std::cerr << "filetype " << s_command << ": --intent must be one of " << s_choices
                  << ". Pass --intent view, for example.\n";
        return false;
    }
    return true;
}

int command_identify(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_no_apps = parse_flag(o_arguments, "--no-apps");
    const bool b_apps = parse_flag(o_arguments, "--apps");
    std::string s_intent;
    if (!parse_intent_option(o_arguments, "identify", s_intent)) {
        return EXIT_USAGE;
    }
    if (b_apps && b_no_apps) {
        std::cerr << "filetype identify: --apps and --no-apps cannot be combined. Pass one of "
                     "them.\n";
        return EXIT_USAGE;
    }
    std::vector<std::string> o_paths;
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if ("--intent" == s_argument) {
                ++u_index;
                continue;
            }
            if (2 <= s_argument.size() && '-' == s_argument[0]) {
                continue;
            }
        }
        o_paths.push_back(s_argument);
    }
    if (o_paths.empty()) {
        std::cerr << "filetype identify: a FILE is required. Pass a file path, for example: "
                     "filetype identify notes.txt\n";
        return EXIT_USAGE;
    }
    const mime::type_index_c o_index = mime::type_index_c::load();
    const desktop::application_index_c o_installed(o_index);
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    json::value_c o_documents = json::value_c::make_array();
    int i_status = EXIT_OK;
    for (std::size_t u_index = 0; u_index < o_paths.size(); ++u_index) {
        if (0 < u_index && !b_json) {
            std::cout << "\n";
        }
        const std::string &s_path = o_paths[u_index];
        const identify::identification_o o_identification = identify::identify(s_path, o_index);
        if (!o_identification.b_exists) {
            i_status = EXIT_FAILURE;
        }
        std::optional<catalog::recommendation_o> o_recommendation;
        if (!b_no_apps) {
            o_recommendation = catalog::recommend(o_identification, o_installed, o_catalog,
                                                  o_index, s_intent);
        }
        if (b_json) {
            json::value_c o_document = o_identification.to_json();
            if (o_recommendation) {
                o_document.set_member("applications", o_recommendation->to_json());
            }
            o_documents.append_item(o_document);
        } else if (o_recommendation) {
            print_recommendation(*o_recommendation, b_apps);
        } else {
            std::cout << o_identification.s_path << "\n";
            std::cout << "  Type:     " << o_identification.s_description << " ("
                      << o_identification.s_mime << ")\n";
            std::cout << "  Category: " << o_identification.s_category_label << "\n";
            std::cout << "  Source:   " << o_identification.s_source << " ("
                      << util::format_fixed(o_identification.d_confidence, 2) << ")\n";
            for (const std::string &s_reason : o_identification.o_reasons) {
                std::cout << "  Why:      " << s_reason << "\n";
            }
        }
    }
    if (b_json) {
        json::value_c o_document = json::value_c::make_object();
        o_document.set_member("files", o_documents);
        print_json_document(o_document);
    }
    return i_status;
}

int print_actions(const catalog::recommendation_o &o_rec,
                  const catalog::application_catalog_c &o_catalog,
                  const catalog::capability_actions_c &o_actions,
                  const catalog::capability_evidence_c &o_evidence,
                  const std::string &s_action, bool b_installed_only, bool b_json) {
    const auto o_groups = o_rec.actions();
    const auto &s_mime = o_rec.o_identification.s_mime;
    if (!s_action.empty() && 0 == o_groups.count(s_action)) {
        std::cerr << "filetype apps: no catalog action '" << s_action << "' for " << s_mime
                  << ". Pass --actions to list recorded actions.\n";
        return EXIT_USAGE;
    }
    auto o_actions_value = json::value_c::make_array();
    bool b_found = false;
    if (!b_json) {
        std::cout << "Catalog actions for " << s_mime << "\n"
                  << "Curated suggestions. Features may vary by version and file.\n";
    }
    for (const auto &[s_id, o_matches] : o_groups) {
        if (!s_action.empty() && s_action != s_id) {
            continue;
        }
        const auto &s_label = o_matches.front().o_capability.label();
        bool b_heading = false;
        auto o_tools = json::value_c::make_array();
        for (const auto &o_match : o_matches) {
            const auto &o_app = o_match.o_application;
            const auto &o_cap = o_match.o_capability;
            if (b_installed_only && !o_app.b_installed) {
                continue;
            }
            b_found = true;
            const discovery::local_observation_o o_observation =
                discovery::observe_claim(*o_app.p_catalog, o_cap, o_actions);
            std::string s_readiness = "other possibilities";
            if (o_app.b_installed && "available" == o_observation.s_status) {
                s_readiness = "ready to use";
            } else if (o_app.b_installed && "unavailable" == o_observation.s_status) {
                s_readiness = "requires components";
            } else if (!o_app.b_installed) {
                s_readiness = "available to install";
            }
            const json::value_c o_evidence_detail =
                o_evidence.evidence_report(o_catalog, o_actions, o_app.p_catalog->s_id, s_mime,
                                           s_id);
            const json::value_c *p_claims = o_evidence_detail.member("claims");
            json::value_c o_claim_evidence = json::value_c::make_object();
            if (nullptr != p_claims && p_claims->is_array() && !p_claims->items().empty()) {
                o_claim_evidence = p_claims->items().front();
            }
            if (!b_json) {
                if (!b_heading) {
                    std::cout << "\n" << s_label << "  (--action " << s_id << ")\n";
                    b_heading = true;
                }
                std::cout << "  " << o_app.s_name << " · "
                          << (o_app.b_installed ? "installed" : "catalog suggestion")
                          << ("cli" == o_app.s_kind ? " · terminal" : "")
                          << ("import" == o_cap.s_support ? " · imports a copy" : " · native")
                          << " · " << s_readiness << "\n    " << o_cap.s_detail << "\n";
                if (!o_observation.o_missing_components.empty()) {
                    std::cout << "    Missing components: "
                              << util::join(o_observation.o_missing_components, ", ") << "\n";
                }
                const catalog::capability_action_o *p_action = o_actions.get(s_id);
                if (nullptr != p_action && !p_action->o_conversion_losses.empty()) {
                    std::cout << "    Potential loss: "
                              << p_action->o_conversion_losses.front() << "\n";
                }
                std::cout << "    Evidence: "
                          << o_claim_evidence.int_or("record_count") << " record(s)";
                if (o_claim_evidence.boolean_or("has_tested_pass", false)) {
                    std::cout << ", tested pass";
                }
                if (o_claim_evidence.member("conflict") &&
                    o_claim_evidence.member("conflict")->is_boolean() &&
                    o_claim_evidence.member("conflict")->as_boolean()) {
                    std::cout << ", conflicting results";
                }
                std::cout << "\n";
                continue;
            }
            auto o_tool = o_cap.to_json();
            o_tool.set_member("id", json::value_c::make_string(o_app.p_catalog->s_id));
            o_tool.set_member("name", json::value_c::make_string(o_app.s_name));
            o_tool.set_member("installed", json::value_c::make_boolean(o_app.b_installed));
            o_tool.set_member("kind", json::value_c::make_string(o_app.s_kind));
            o_tool.set_member("readiness", json::value_c::make_string(s_readiness));
            o_tool.set_member("local", o_observation.to_json());
            o_tool.set_member("evidence_report", o_claim_evidence);
            if (const catalog::capability_action_o *p_action = o_actions.get(s_id)) {
                auto o_requires = json::value_c::make_array();
                for (const std::string &s_dep : p_action->o_dependencies) {
                    o_requires.append_item(json::value_c::make_string(s_dep));
                }
                auto o_losses = json::value_c::make_array();
                for (const std::string &s_loss : p_action->o_conversion_losses) {
                    o_losses.append_item(json::value_c::make_string(s_loss));
                }
                o_tool.set_member("requires", o_requires);
                o_tool.set_member("conversion_losses", o_losses);
                o_tool.set_member("produces_separate_output",
                                  json::value_c::make_boolean(p_action->b_separate_output));
            }
            o_tools.append_item(o_tool);
        }
        if (!o_tools.items().empty()) {
            auto o_group = json::value_c::make_object();
            o_group.set_member("action", json::value_c::make_string(s_id));
            o_group.set_member("label", json::value_c::make_string(s_label));
            if (const catalog::capability_action_o *p_action = o_actions.get(s_id)) {
                o_group.set_member("action_definition", p_action->to_json());
            }
            o_group.set_member("tools", o_tools);
            o_actions_value.append_item(o_group);
        }
    }
    if (b_json) {
        auto o_document = json::value_c::make_object();
        o_document.set_member("mime", json::value_c::make_string(s_mime));
        o_document.set_member("actions", o_actions_value);
        print_json_document(o_document);
    } else if (!b_found) {
        std::cout << "No matching actions recorded. Run filetype apps without the action filter to "
                     "list applications.\n";
    }
    return EXIT_OK;
}

int print_compare(const catalog::recommendation_o &o_rec,
                  const catalog::application_catalog_c &o_catalog,
                  const catalog::capability_actions_c &o_actions,
                  const catalog::capability_evidence_c &o_evidence,
                  const std::string &s_compare, bool b_json) {
    std::vector<std::string> o_requested;
    for (const std::string &s_raw : util::split(s_compare, ',')) {
        const std::string s_id = util::trim(s_raw);
        if (!s_id.empty()) {
            o_requested.push_back(s_id);
        }
    }
    if (o_requested.empty()) {
        std::cerr << "filetype apps: --compare needs one or more comma-separated application IDs.\n";
        return EXIT_USAGE;
    }
    const std::string s_mime = o_rec.o_identification.s_mime;
    auto o_document = json::value_c::make_object();
    o_document.set_member("mime", json::value_c::make_string(s_mime));
    auto o_apps = json::value_c::make_array();
    for (const std::string &s_wanted : o_requested) {
        const std::string s_lower = util::to_lower(s_wanted);
        const catalog::ranked_application_o *p_match = nullptr;
        const std::vector<catalog::ranked_application_o> o_all = o_rec.all();
        for (const auto &o_app : o_all) {
            if (util::to_lower(o_app.s_identifier) == s_lower ||
                util::to_lower(o_app.s_name) == s_lower ||
                (o_app.p_catalog && util::to_lower(o_app.p_catalog->s_id) == s_lower)) {
                p_match = &o_app;
                break;
            }
        }
        if (nullptr == p_match) {
            std::cerr << "filetype apps: no application '" << s_wanted << "' matches this file.\n";
            return EXIT_USAGE;
        }
        auto o_entry = p_match->to_json();
        auto o_caps = json::value_c::make_array();
        if (p_match->p_catalog) {
            for (const auto &o_cap : p_match->p_catalog->o_capabilities) {
                if (o_cap.s_mime != s_mime) {
                    continue;
                }
                auto o_cap_value = o_cap.to_json();
                const discovery::local_observation_o o_local =
                    discovery::observe_claim(*p_match->p_catalog, o_cap, o_actions);
                const json::value_c o_ev = o_evidence.evidence_report(
                    o_catalog, o_actions, p_match->p_catalog->s_id, s_mime, o_cap.s_action);
                o_cap_value.set_member("local", o_local.to_json());
                std::string s_readiness = "other possibilities";
                if (p_match->b_installed && "available" == o_local.s_status) {
                    s_readiness = "ready to use";
                } else if (p_match->b_installed && "unavailable" == o_local.s_status) {
                    s_readiness = "requires components";
                } else if (!p_match->b_installed) {
                    s_readiness = "available to install";
                }
                o_cap_value.set_member("readiness", json::value_c::make_string(s_readiness));
                if (const json::value_c *p_claims = o_ev.member("claims")) {
                    if (p_claims->is_array() && !p_claims->items().empty()) {
                        o_cap_value.set_member("evidence_report", p_claims->items().front());
                    }
                }
                o_caps.append_item(o_cap_value);
            }
        }
        o_entry.set_member("capabilities", o_caps);
        o_apps.append_item(o_entry);
    }
    o_document.set_member("applications", o_apps);
    if (b_json) {
        print_json_document(o_document);
    } else {
        std::cout << "Compare for " << s_mime << "\n";
        for (const auto &o_app : o_apps.items()) {
            std::cout << "\n" << o_app.string_or("name") << " (" << o_app.string_or("id") << ") · "
                      << (o_app.boolean_or("installed", false) ? "installed" : "available") << "\n";
            if (const json::value_c *p_caps = o_app.member("capabilities")) {
                for (const auto &o_cap : p_caps->items()) {
                    std::cout << "  " << o_cap.string_or("label") << " · "
                              << (o_cap.string_or("support") == "import" ? "imports a copy"
                                                                        : "native")
                              << " · evidence " << o_cap.string_or("evidence") << "\n";
                    if (const json::value_c *p_local = o_cap.member("local")) {
                        std::cout << "    Local: " << p_local->string_or("status") << " — "
                                  << p_local->string_or("summary") << "\n";
                    }
                    if (const json::value_c *p_ev = o_cap.member("evidence_report")) {
                        std::cout << "    Evidence records: " << p_ev->int_or("record_count")
                                  << "\n";
                    }
                }
            }
        }
    }
    return EXIT_OK;
}

int command_apps(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_installed_only = parse_flag(o_arguments, "--installed-only");
    std::string s_intent;
    if (!parse_intent_option(o_arguments, "apps", s_intent)) {
        return EXIT_USAGE;
    }
    const bool b_actions = parse_flag(o_arguments, "--actions");
    bool b_action = false;
    const std::string s_action = option_value(o_arguments, "--action", b_action);
    bool b_compare = false;
    const std::string s_compare = option_value(o_arguments, "--compare", b_compare);
    if (b_compare && s_compare.empty()) {
        std::cerr << "filetype apps: --compare needs comma-separated application IDs. "
                     "Pass --compare okular,xournalpp.\n";
        return EXIT_USAGE;
    }
    if (b_action && (s_action.empty() || '-' == s_action.front())) {
        std::cerr << "filetype apps: --action needs a name. Pass --actions to list names.\n";
        return EXIT_USAGE;
    }
    if ((b_action && b_actions) || ((b_action || b_actions) && !s_intent.empty()) ||
        (b_compare && (b_action || b_actions))) {
        std::cerr << "filetype apps: choose one of --action, --actions, --compare or --intent.\n";
        return EXIT_USAGE;
    }
    bool b_has_mime = false;
    const std::string s_mime_option = option_value(o_arguments, "--mime", b_has_mime);
    if (b_has_mime && (s_mime_option.empty() || util::starts_with(s_mime_option, "-"))) {
        std::cerr << "filetype apps: --mime needs a MIME type. Pass --mime text/plain, for "
                     "example.\n";
        return EXIT_USAGE;
    }
    if (b_has_mime && !mime::is_valid_mime(s_mime_option)) {
        std::cerr << "filetype apps: invalid MIME type " << s_mime_option
                  << ". Pass a type such as text/plain, for example: --mime text/plain\n";
        return EXIT_USAGE;
    }
    std::string s_path;
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if ("--mime" == s_argument || "--intent" == s_argument ||
                "--action" == s_argument || "--compare" == s_argument) {
                ++u_index;
                continue;
            }
            if (util::starts_with(s_argument, "--mime=") ||
                util::starts_with(s_argument, "--intent=") ||
                util::starts_with(s_argument, "--")) {
                continue;
            }
        }
        if (s_path.empty()) {
            s_path = s_argument;
        } else {
            std::cerr << "filetype apps: unexpected argument '" << s_argument
                      << "'. Pass one FILE, for example: filetype apps notes.txt, or pass "
                         "--mime TYPE.\n";
            return EXIT_USAGE;
        }
    }
    if (!s_mime_option.empty() && !s_path.empty()) {
        std::cerr << "filetype apps: --mime and FILE cannot be combined. Pass a FILE or "
                     "--mime TYPE, not both.\n";
        return EXIT_USAGE;
    }
    const mime::type_index_c o_index = mime::type_index_c::load();
    const desktop::application_index_c o_installed(o_index);
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    identify::identification_o o_identification;
    std::string s_mime;
    std::string s_description;
    if (!s_mime_option.empty()) {
        s_mime = mime::normalize_mime(s_mime_option);
        s_description = o_index.description(s_mime);
        o_identification.s_path = s_mime;
        o_identification.s_mime = s_mime;
        o_identification.s_description = s_description;
        o_identification.s_category = o_index.category(s_mime);
        o_identification.s_category_label = mime::category_label(o_identification.s_category);
        o_identification.s_source = "mime";
        o_identification.d_confidence = 1.0;
        o_identification.o_magic.s_mime = s_mime;
        o_identification.b_exists = true;
    } else {
        if (s_path.empty()) {
            std::cerr << "filetype apps: a FILE or --mime TYPE is required. Pass a file path, "
                         "for example: filetype apps notes.txt\n";
            return EXIT_USAGE;
        }
        o_identification = identify::identify(s_path, o_index);
        if (!o_identification.b_exists) {
            std::cerr << "filetype apps: " << missing_reason(o_identification) << ": " << s_path
                      << "\n";
            return EXIT_FAILURE;
        }
        s_mime = o_identification.s_mime;
        s_description = o_identification.s_description;
    }
    const catalog::recommendation_o o_recommendation =
        catalog::recommend(o_identification, o_installed, o_catalog, o_index, s_intent);
    const catalog::capability_actions_c o_actions = catalog::capability_actions_c::load();
    const catalog::capability_evidence_c o_evidence = catalog::capability_evidence_c::load();
    if (b_compare) {
        return print_compare(o_recommendation, o_catalog, o_actions, o_evidence, s_compare,
                             b_json);
    }
    if (b_actions || b_action) {
        return print_actions(o_recommendation, o_catalog, o_actions, o_evidence, s_action,
                             b_installed_only, b_json);
    }
    if (b_json) {
        json::value_c o_document = json::value_c::make_object();
        o_document.set_member("path", s_path.empty() ? json::value_c::make_null()
                                                     : json::value_c::make_string(s_path));
        o_document.set_member("mime", json::value_c::make_string(s_mime));
        o_document.set_member("description", json::value_c::make_string(s_description));
        json::value_c o_applications = o_recommendation.to_json();
        if (b_installed_only) {
            o_applications.set_member("available", json::value_c::make_array());
        }
        o_document.set_member("applications", o_applications);
        print_json_document(o_document);
        return EXIT_OK;
    }
    std::cout << (s_path.empty() ? s_mime : s_path) << ": " << s_description << " ("
              << s_mime << ")\n\n";
    if (!o_recommendation.o_installed.empty()) {
        std::vector<std::vector<std::string>> o_rows;
        for (const auto &o_application : o_recommendation.o_installed) {
            o_rows.push_back(app_line(o_application));
        }
        std::cout << "Installed applications\n";
        std::cout << table_text({"Status", "Application", "Maturity", "Popularity", "Role",
                                 "Usefulness", "Purpose"},
                                o_rows, {11, 28, 10, 10, 12, 12, 58});
        for (const auto &o_application : o_recommendation.o_installed) {
            print_application_why(o_application);
        }
    } else {
        std::cout << "Installed applications: none\n\n";
        std::cout << "Attention: no installed application can open this file.\n";
    }
    if (!b_installed_only && !o_recommendation.o_available.empty()) {
        std::vector<std::vector<std::string>> o_rows;
        for (const auto &o_application : o_recommendation.o_available) {
            std::vector<std::string> o_row = app_line(o_application);
            std::vector<std::string> o_methods;
            for (const auto &o_pair : o_application.o_install) {
                o_methods.push_back(o_pair.first);
            }
            std::sort(o_methods.begin(), o_methods.end());
            const std::string s_methods =
                o_methods.empty() ? "no recorded package" : util::join(o_methods, ", ");
            o_row.back() += " [" + s_methods + "]";
            o_rows.push_back(o_row);
        }
        std::cout << "\nApplications worth installing\n";
        std::cout << table_text({"Status", "Application", "Maturity", "Popularity", "Role",
                                 "Usefulness", "Purpose"},
                                o_rows, {11, 28, 10, 10, 12, 12, 78});
        for (const auto &o_application : o_recommendation.o_available) {
            print_application_why(o_application);
        }
    }
    if (!o_recommendation.o_notes.empty()) {
        std::cout << "\n";
        for (const std::string &s_note : o_recommendation.o_notes) {
            if (!s_note.empty()) {
                std::cout << "Note: " << s_note << "\n";
            }
        }
    }
    return EXIT_OK;
}

int command_open(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_default = parse_flag(o_arguments, "--default");
    const bool b_print_only = parse_flag(o_arguments, "--print");
    bool b_has_app = false;
    const std::string s_app_argument = option_value(o_arguments, "--app", b_has_app);
    if (b_default && b_has_app) {
        std::cerr << "filetype open: --default and --app cannot be combined. Pass one of "
                     "them.\n";
        return EXIT_USAGE;
    }
    if (b_has_app && (s_app_argument.empty() || util::starts_with(s_app_argument, "-"))) {
        std::cerr << "filetype open: --app needs an application name. Pass --app gedit, for "
                     "example.\n";
        return EXIT_USAGE;
    }
    std::string s_path;
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if ("--app" == s_argument) {
                ++u_index;
                continue;
            }
            if (util::starts_with(s_argument, "--app=") ||
                util::starts_with(s_argument, "--")) {
                continue;
            }
        }
        if (s_path.empty()) {
            s_path = s_argument;
        } else {
            std::cerr << "filetype open: unexpected argument '" << s_argument
                      << "'. Pass one FILE, for example: filetype open notes.txt\n";
            return EXIT_USAGE;
        }
    }
    if (s_path.empty()) {
        std::cerr << "filetype open: a FILE is required. Pass a file path, for example: "
                     "filetype open notes.txt\n";
        return EXIT_USAGE;
    }
    const mime::type_index_c o_index = mime::type_index_c::load();
    const desktop::application_index_c o_installed(o_index);
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    const identify::identification_o o_identification = identify::identify(s_path, o_index);
    if (!o_identification.b_exists) {
        std::cerr << "filetype open: " << missing_reason(o_identification) << ": " << s_path
                  << "\n";
        return EXIT_FAILURE;
    }
    if (b_default) {
        const launch::launch_result_o o_result =
            launch::open_default(o_identification.s_path, b_print_only);
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("result", o_result.to_json());
            print_json_document(o_document);
        } else {
            std::cout << o_result.s_message << "\n";
            if (b_print_only) {
                std::cout << launch::command_text(o_result.o_command) << "\n";
            }
        }
        return o_result.b_ok ? EXIT_OK : EXIT_FAILURE;
    }
    const catalog::recommendation_o o_recommendation =
        catalog::recommend(o_identification, o_installed, o_catalog, o_index);
    const std::vector<catalog::ranked_application_o> o_all = o_recommendation.all();
    const catalog::ranked_application_o *p_application = nullptr;
    if (!s_app_argument.empty()) {
        const std::string s_lower = util::to_lower(s_app_argument);
        for (const catalog::ranked_application_o &o_candidate : o_all) {
            if (s_app_argument == o_candidate.s_identifier ||
                s_app_argument == o_candidate.desktop_id() ||
                s_app_argument == o_candidate.s_name ||
                s_lower == util::to_lower(o_candidate.s_name) ||
                s_lower == util::to_lower(o_candidate.s_identifier) ||
                s_lower == util::to_lower(o_candidate.desktop_id()) ||
                (o_candidate.p_catalog &&
                 (s_app_argument == o_candidate.p_catalog->s_id ||
                  s_lower == util::to_lower(o_candidate.p_catalog->s_id)))) {
                p_application = &o_candidate;
                break;
            }
        }
    } else {
        if (o_recommendation.o_default && o_recommendation.o_default->b_usable) {
            p_application = &*o_recommendation.o_default;
        } else {
            for (const catalog::ranked_application_o &o_candidate :
                 o_recommendation.o_installed) {
                if (o_candidate.b_usable) {
                    p_application = &o_candidate;
                    break;
                }
            }
        }
    }
    if (nullptr == p_application) {
        if (!s_app_argument.empty()) {
            std::cerr << "filetype open: no application matched " << s_app_argument << ".\n";
            return EXIT_USAGE;
        }
        if (o_recommendation.b_unhandled) {
            std::cout << "filetype open: no installed application can open this file.\n";
            std::cout << "Run 'filetype apps' to see what could be installed, or 'filetype "
                         "choose' for the window.\n";
            return EXIT_NEEDS_ATTENTION;
        }
        std::cerr << "filetype open: no application matched; use --app or --default.\n";
        return EXIT_USAGE;
    }
    if (!p_application->b_installed) {
        std::cerr << "filetype open: " << p_application->s_name << " is not installed.\n";
        if (p_application->p_catalog) {
            for (const auto &o_command : catalog::install_commands(*p_application->p_catalog)) {
                auto o_found = o_command.find("command");
                if (o_found != o_command.end()) {
                    std::cerr << "  " << o_found->second << "\n";
                }
            }
        }
        return EXIT_NOT_INSTALLED;
    }
    if (!p_application->o_desktop) {
        std::cerr << "filetype open: " << p_application->s_name
                  << " has no desktop entry to launch.\n";
        return EXIT_FAILURE;
    }
    if (!p_application->b_usable) {
        std::cerr << "filetype open: " << p_application->s_name
                  << " is installed but not usable here.\n";
        if (p_application->p_catalog) {
            for (const auto &o_command : catalog::install_commands(*p_application->p_catalog)) {
                auto o_found = o_command.find("command");
                if (o_found != o_command.end()) {
                    std::cerr << "  " << o_found->second << "\n";
                }
            }
        }
        return EXIT_FAILURE;
    }
    const launch::launch_result_o o_result = launch::launch_application(
        *p_application->o_desktop, o_identification.s_path, b_print_only);
    if (b_json) {
        json::value_c o_document = json::value_c::make_object();
        o_document.set_member("result", o_result.to_json());
        o_document.set_member("application", p_application->to_json());
        print_json_document(o_document);
    } else {
        std::cout << o_result.s_message << "\n";
        if (b_print_only) {
            std::cout << launch::command_text(o_result.o_command) << "\n";
        }
    }
    return o_result.b_ok ? EXIT_OK : EXIT_FAILURE;
}

int command_choose(const std::vector<std::string> &o_arguments) {
    const bool b_self_test = parse_flag(o_arguments, "--self-test");
    std::string s_path;
    bool b_options_done = false;
    for (const std::string &s_argument : o_arguments) {
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if (util::starts_with(s_argument, "--")) {
                continue;
            }
        }
        if (s_path.empty()) {
            s_path = s_argument;
        } else {
            std::cerr << "filetype choose: unexpected argument '" << s_argument
                      << "'. Pass one FILE, for example: filetype choose notes.txt\n";
            return EXIT_USAGE;
        }
    }
    if (s_path.empty()) {
        std::cerr << "filetype choose: a FILE is required. Pass a file path, for example: "
                     "filetype choose notes.txt\n";
        return EXIT_USAGE;
    }
    if (!gtk_chooser_available()) {
        std::cerr << "filetype choose: the graphical chooser is unavailable: this build was "
                     "made without GTK4\n";
        return EXIT_FAILURE;
    }
    return gtk_chooser_run(s_path, b_self_test);
}

int command_handle(const std::vector<std::string> &o_arguments) {
    const bool b_self_test = parse_flag(o_arguments, "--self-test");
    std::string s_path;
    bool b_options_done = false;
    for (const std::string &s_argument : o_arguments) {
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if (util::starts_with(s_argument, "--")) {
                continue;
            }
        }
        if (s_path.empty()) {
            s_path = s_argument;
        } else {
            std::cerr << "filetype handle: unexpected argument '" << s_argument
                      << "'. Pass one FILE, for example: filetype handle notes.txt\n";
            return EXIT_USAGE;
        }
    }
    if (s_path.empty()) {
        std::cerr << "filetype handle: a FILE is required. Pass a file path, for example: "
                     "filetype handle notes.txt\n";
        return EXIT_USAGE;
    }
    if (gtk_chooser_available()) {
        const int i_status = gtk_chooser_run(s_path, b_self_test);
        if (0 == i_status) {
            return 0;
        }
    }
    std::cerr << "filetype handle: the graphical chooser is unavailable\n";
    const mime::type_index_c o_index = mime::type_index_c::load();
    const identify::identification_o o_id = identify::identify(s_path, o_index);
    std::cout << o_id.s_path << ": " << o_id.s_description << " (" << o_id.s_mime << ")\n";
    return EXIT_FAILURE;
}

void collect_scan_files(const std::string &s_root, const std::string &s_directory,
                        int i_depth, int i_max_depth, bool b_include_hidden,
                        std::vector<std::string> &o_files, long long &i_errors) {
    if (0 <= i_max_depth && i_depth > i_max_depth) {
        return;
    }
    DIR *p_directory = ::opendir(s_directory.c_str());
    if (nullptr == p_directory) {
        ++i_errors;
        return;
    }
    std::vector<std::string> o_names;
    while (const struct dirent *p_entry = ::readdir(p_directory)) {
        const std::string s_name = p_entry->d_name;
        if ("." == s_name || ".." == s_name) {
            continue;
        }
        if (!b_include_hidden && !s_name.empty() && '.' == s_name[0]) {
            continue;
        }
        o_names.push_back(s_name);
    }
    ::closedir(p_directory);
    std::sort(o_names.begin(), o_names.end());
    std::vector<std::string> o_subdirectories;
    for (const std::string &s_name : o_names) {
        const std::string s_path = ("/" == s_directory ? "" : s_directory) + "/" + s_name;
        struct stat o_status;
        if (0 != ::lstat(s_path.c_str(), &o_status)) {
            ++i_errors;
            continue;
        }
        if (S_ISDIR(o_status.st_mode)) {
            o_subdirectories.push_back(s_path);
        } else {
            o_files.push_back(s_path);
        }
    }
    for (const std::string &s_subdirectory : o_subdirectories) {
        collect_scan_files(s_root, s_subdirectory, i_depth + 1, i_max_depth,
                           b_include_hidden, o_files, i_errors);
    }
}

int command_scan(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_unhandled_only = parse_flag(o_arguments, "--unhandled-only");
    const bool b_include_hidden = parse_flag(o_arguments, "--include-hidden");
    const bool b_fail_on_unhandled = parse_flag(o_arguments, "--fail-on-unhandled");
    long long i_depth = -1;
    bool b_depth_present = false;
    if (!parse_int_option(o_arguments, "--depth", i_depth, b_depth_present)) {
        std::cerr << "filetype scan: --depth needs a whole number. Pass --depth 2, or --depth "
                     "-1 for no limit.\n";
        return EXIT_USAGE;
    }
    if (-1 > i_depth) {
        std::cerr << "filetype scan: --depth must be -1 or at least 0. Pass --depth 2, or "
                     "--depth -1 for no limit.\n";
        return EXIT_USAGE;
    }
    if (i_depth > std::numeric_limits<int>::max()) {
        std::cerr << "filetype scan: --depth is too large. Pass a smaller --depth, or --depth "
                     "-1 for no limit.\n";
        return EXIT_USAGE;
    }
    long long i_limit = 0;
    bool b_limit_present = false;
    if (!parse_int_option(o_arguments, "--limit", i_limit, b_limit_present)) {
        std::cerr << "filetype scan: --limit needs a whole number. Pass --limit 0 for no "
                     "limit, or --limit 100 for a count.\n";
        return EXIT_USAGE;
    }
    if (i_limit < 0) {
        std::cerr << "filetype scan: --limit must be at least 0. Pass --limit 0 for no limit, "
                     "or --limit 100 for a count.\n";
        return EXIT_USAGE;
    }
    std::vector<std::string> o_directories;
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if ("--depth" == s_argument || "--limit" == s_argument) {
                ++u_index;
                continue;
            }
            if (util::starts_with(s_argument, "--")) {
                continue;
            }
        }
        o_directories.push_back(util::expand_user(s_argument));
    }
    if (o_directories.empty()) {
        o_directories.push_back(paths::home() + "/Downloads");
    }
    const mime::type_index_c o_index = mime::type_index_c::load();
    const desktop::application_index_c o_installed(o_index);
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    json::value_c o_files_json = json::value_c::make_array();
    long long i_files = 0;
    long long i_unhandled = 0;
    long long i_handled = 0;
    long long i_errors = 0;
    long long i_skipped = 0;
    bool b_stop = false;
    for (const std::string &s_root : o_directories) {
        if (b_stop) {
            break;
        }
        struct stat o_root_status;
        errno = 0;
        if (0 != ::stat(s_root.c_str(), &o_root_status)) {
            const int i_stat_error = errno;
            ++i_errors;
            if (!b_json) {
                std::cerr << "filetype scan: "
                          << ((EACCES == i_stat_error || EPERM == i_stat_error)
                                  ? "permission denied: "
                                  : "no such directory: ")
                          << s_root << "\n";
            }
            continue;
        }
        std::vector<std::string> o_candidates;
        if (S_ISREG(o_root_status.st_mode)) {
            o_candidates.push_back(s_root);
        } else if (S_ISDIR(o_root_status.st_mode)) {
            std::string s_directory = s_root;
            while (1 < s_directory.size() && '/' == s_directory.back()) {
                s_directory.pop_back();
            }
            collect_scan_files(s_root, s_directory, 0, static_cast<int>(i_depth),
                               b_include_hidden, o_candidates, i_errors);
        } else {
            ++i_skipped;
        }
        for (const std::string &s_path : o_candidates) {
            if (0 < i_limit && i_files >= i_limit) {
                b_stop = true;
                break;
            }
            struct stat o_status;
            if (0 != ::lstat(s_path.c_str(), &o_status)) {
                ++i_skipped;
                continue;
            }
            if (!S_ISREG(o_status.st_mode) || S_ISLNK(o_status.st_mode)) {
                ++i_skipped;
                continue;
            }
            const identify::identification_o o_identification =
                identify::identify(s_path, o_index, false);
            const catalog::recommendation_o o_recommendation =
                catalog::recommend(o_identification, o_installed, o_catalog, o_index);
            ++i_files;
            if (0 == i_files % 100) {
                std::cerr << "filetype scan: checked " << i_files << " files\n";
            }
            if (o_recommendation.b_unhandled) {
                ++i_unhandled;
            } else {
                ++i_handled;
            }
            if (b_unhandled_only && !o_recommendation.b_unhandled) {
                continue;
            }
            int i_installed_count = 0;
            for (const auto &o_application : o_recommendation.o_installed) {
                if (o_application.b_usable) {
                    ++i_installed_count;
                }
            }
            if (b_json) {
                json::value_c o_item = json::value_c::make_object();
                o_item.set_member("path", json::value_c::make_string(o_identification.s_path));
                o_item.set_member("mime", json::value_c::make_string(o_identification.s_mime));
                o_item.set_member("description",
                                  json::value_c::make_string(o_identification.s_description));
                o_item.set_member("category",
                                  json::value_c::make_string(o_identification.s_category));
                o_item.set_member("size", json::value_c::make_int(o_identification.i_size));
                o_item.set_member("unhandled",
                                  json::value_c::make_boolean(o_recommendation.b_unhandled));
                o_item.set_member(
                    "default",
                    json::value_c::make_string(o_recommendation.o_default
                                                   ? o_recommendation.o_default->s_name
                                                   : ""));
                o_item.set_member("installed_count",
                                  json::value_c::make_int(i_installed_count));
                o_item.set_member("available_count",
                                  json::value_c::make_int(o_recommendation.o_available.size()));
                o_files_json.append_item(o_item);
            } else {
                std::cout << pad_right(o_recommendation.b_unhandled ? "NEEDS HELP" : "ok", 10)
                          << " " << pad_right(o_identification.s_mime, 42) << " "
                          << o_identification.s_path << "  (default: "
                          << (o_recommendation.o_default ? o_recommendation.o_default->s_name
                                                         : "none")
                          << ")\n";
            }
        }
    }
    if (b_json) {
        json::value_c o_document = json::value_c::make_object();
        json::value_c o_roots = json::value_c::make_array();
        for (const std::string &s_root : o_directories) {
            o_roots.append_item(json::value_c::make_string(s_root));
        }
        o_document.set_member("roots", o_roots);
        o_document.set_member("files", o_files_json);
        json::value_c o_summary = json::value_c::make_object();
        o_summary.set_member("files", json::value_c::make_int(i_files));
        o_summary.set_member("unhandled", json::value_c::make_int(i_unhandled));
        o_summary.set_member("handled", json::value_c::make_int(i_handled));
        o_summary.set_member("errors", json::value_c::make_int(i_errors));
        o_summary.set_member("skipped", json::value_c::make_int(i_skipped));
        o_document.set_member("summary", o_summary);
        print_json_document(o_document);
    } else {
        std::cout << "\nScanned " << i_files << " file(s): " << i_unhandled
                  << " need help, " << i_handled << " handled, " << i_skipped
                  << " skipped, " << i_errors << " error(s).\n";
    }
    if (b_fail_on_unhandled && 0 < i_unhandled) {
        return EXIT_NEEDS_ATTENTION;
    }
    return 0 == i_errors ? EXIT_OK : EXIT_FAILURE;
}

int command_handler(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_dry_run = parse_flag(o_arguments, "--dry-run");
    const bool b_no_defaults = parse_flag(o_arguments, "--no-defaults");
    const bool b_no_nautilus = parse_flag(o_arguments, "--no-nautilus");
    std::string s_action;
    bool b_action_seen = false;
    bool b_options_done = false;
    for (const std::string &s_argument : o_arguments) {
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if (util::starts_with(s_argument, "--")) {
                continue;
            }
        }
        if (b_action_seen) {
            std::cerr << "filetype handler: unexpected argument '" << s_argument
                      << "'. Pass one action: status, install, or uninstall. "
                         "No changes were made.\n";
            return EXIT_USAGE;
        }
        s_action = s_argument;
        b_action_seen = true;
    }
    if ("status" == s_action) {
        const mime::type_index_c o_index = mime::type_index_c::load();
        const desktop::application_index_c o_installed(o_index, false);
        const integration::handler_status_o o_status =
            integration::handler_status(o_index, o_installed);
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("handler", o_status.to_json());
            print_json_document(o_document);
        } else {
            std::cout << "Handler installed: " << (o_status.b_installed ? "yes" : "no") << "\n";
            std::cout << "  Desktop entry:   " << o_status.s_desktop_entry << " ("
                      << (o_status.b_desktop_entry_present ? "present" : "missing") << ")\n";
            std::cout << "  Manifest:        " << o_status.s_manifest_path << "\n";
            std::cout << "  Icon:            "
                      << (o_status.b_icon_present ? "present" : "missing") << "\n";
            std::cout << "  File types:      " << o_status.i_handler_mime_types << "\n";
            std::cout << "  Defaults owned:  " << o_status.i_defaults_owned << "\n";
            std::cout << "  Still unhandled: " << o_status.i_unhandled_types << "\n";
            std::cout << "  Installed apps:  " << o_status.i_installed_applications << "\n";
            std::cout << "  Catalog apps:    " << o_status.i_catalog_applications << "\n";
            std::cout << "  Nautilus:        available="
                      << (o_status.b_nautilus_available ? "true" : "false")
                      << " installed=" << (o_status.b_nautilus_installed ? "true" : "false")
                      << "\n";
            for (const std::string &s_note : o_status.o_notes) {
                std::cout << "  Note: " << s_note << "\n";
            }
        }
        return o_status.b_installed ? EXIT_OK : EXIT_NOT_INSTALLED;
    }
    if ("install" == s_action) {
        const mime::type_index_c o_index = mime::type_index_c::load();
        const desktop::application_index_c o_installed(o_index, false);
        const integration::install_result_o o_result = integration::install_handler(
            o_index, o_installed, !b_no_defaults, !b_no_nautilus, b_dry_run);
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("result", o_result.to_json());
            print_json_document(o_document);
        } else if (o_result.b_ok) {
            std::cout << (o_result.b_dry_run ? "Would install" : "Installed")
                      << " Discover Applications…\n";
            std::cout << "  Desktop entry: " << o_result.s_desktop_entry << "\n";
            std::cout << "  Icon:          " << o_result.s_icon << "\n";
            std::cout << "  File types:    " << o_result.i_handler_mime_types << "\n";
            std::cout << (b_dry_run ? "  Defaults to set: " : "  Defaults set:  ")
                      << o_result.i_defaults_set << "\n";
            std::cout << "  Already had a handler: " << o_result.i_already_handled << "\n";
            if (!o_result.s_nautilus_extension.empty()) {
                std::cout << "  Nautilus:      " << o_result.s_nautilus_extension << "\n";
            }
            for (const std::string &s_note : o_result.o_notes) {
                std::cout << "  Note: " << s_note << "\n";
            }
            if (b_dry_run) {
                std::cout << "\nNo changes were made.\n";
            } else {
                if (0 < o_result.i_defaults_set) {
                    std::cout << "\nDouble-clicking a file of a newly assigned type now opens "
                                 "this chooser.\n";
                }
                if (!o_result.s_nautilus_extension.empty()) {
                    std::cout << "Right-click a file and choose 'Choose Application…' when the "
                                 "Nautilus extension is active.\n";
                }
            }
        } else {
            std::cout << "Could not install Discover Applications…\n";
            for (const std::string &s_note : o_result.o_notes) {
                std::cout << "  Note: " << s_note << "\n";
            }
        }
        return o_result.b_ok ? EXIT_OK : EXIT_FAILURE;
    }
    if ("uninstall" == s_action) {
        const bool b_manifest_present = util::path_is_file(paths::handler_manifest_path());
        const integration::uninstall_result_o o_result =
            integration::uninstall_handler(b_dry_run);
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("result", o_result.to_json());
            print_json_document(o_document);
        } else if (o_result.b_ok) {
            std::cout << (b_dry_run ? "Would remove" : "Removed") << " Discover Applications…\n";
            std::cout << "  Restored defaults: " << o_result.i_restored_defaults << "\n";
            std::cout << "  Kept user choices: " << o_result.i_kept_user_defaults << "\n";
            for (const std::string &s_path : o_result.o_removed_files) {
                std::cout << "  " << s_path << "\n";
            }
            for (const std::string &s_note : o_result.o_notes) {
                std::cout << "  Note: " << s_note << "\n";
            }
        } else {
            std::cout << "Could not remove Discover Applications…\n";
            for (const std::string &s_note : o_result.o_notes) {
                std::cout << "  Note: " << s_note << "\n";
            }
        }
        if (o_result.b_ok) {
            return EXIT_OK;
        }
        return b_manifest_present ? EXIT_FAILURE : EXIT_NOT_INSTALLED;
    }
    std::cerr << "filetype handler: unknown action " << s_action << "\n";
    return EXIT_USAGE;
}

int command_catalog(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_missing_evidence = parse_flag(o_arguments, "--missing-evidence");
    bool b_application = false;
    bool b_mime = false;
    bool b_action = false;
    bool b_as_of = false;
    bool b_review_days = false;
    const std::string s_application_opt =
        option_value(o_arguments, "--application", b_application);
    const std::string s_mime_opt = option_value(o_arguments, "--mime", b_mime);
    const std::string s_action_opt = option_value(o_arguments, "--action", b_action);
    const std::string s_as_of = option_value(o_arguments, "--as-of", b_as_of);
    long long i_review_days = 365;
    if (!parse_int_option(o_arguments, "--review-days", i_review_days, b_review_days) ||
        (b_review_days && 1 > i_review_days)) {
        std::cerr << "filetype catalog: --review-days needs a positive number of days.\n";
        return EXIT_USAGE;
    }
    std::vector<std::string> o_positional;
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if (util::starts_with(s_argument, "--")) {
                if (std::string::npos == s_argument.find('=') &&
                    ("--application" == s_argument || "--mime" == s_argument ||
                     "--action" == s_argument || "--as-of" == s_argument ||
                     "--review-days" == s_argument) &&
                    u_index + 1 < o_arguments.size()) {
                    ++u_index;
                }
                continue;
            }
        }
        o_positional.push_back(s_argument);
    }
    const std::string s_action = o_positional.empty() ? "" : o_positional[0];
    if (("stats" == s_action || "validate" == s_action || "coverage" == s_action ||
         "research" == s_action) &&
        1 < o_positional.size()) {
        std::cerr << "filetype catalog " << s_action << ": unexpected argument '" << o_positional[1]
                  << "'. Run filetype catalog " << s_action << " without a target.\n";
        return EXIT_USAGE;
    }
    if (("search" == s_action || "show" == s_action) && 2 < o_positional.size()) {
        std::cerr << "filetype catalog " << s_action << ": unexpected argument '" << o_positional[2]
                  << "'. "
                  << ("search" == s_action
                          ? "Quote a multiword query, for example: \"image editor\"."
                          : "Pass one application ID, for example: org.gimp.GIMP.")
                  << "\n";
        return EXIT_USAGE;
    }
    if ("evidence" == s_action && 2 < o_positional.size()) {
        std::cerr << "filetype catalog evidence: unexpected argument '" << o_positional[2]
                  << "'. Pass one application ID or use --application ID.\n";
        return EXIT_USAGE;
    }
    const std::string s_target = 1 < o_positional.size() ? o_positional[1] : "";
    catalog::application_catalog_c o_catalog;
    try {
        o_catalog = catalog::application_catalog_c::load();
    } catch (const catalog::catalog_error_c &o_error) {
        std::cerr << "filetype catalog: " << o_error.what() << "\n";
        return EXIT_FAILURE;
    }
    if ("stats" == s_action) {
        const json::value_c o_stats = o_catalog.stats_json();
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("catalog", o_stats);
            print_json_document(o_document);
        } else {
            std::cout << "Catalog: " << o_stats.string_or("path") << "\n";
            std::cout << "  Applications: " << o_stats.int_or("applications") << "\n";
            std::cout << "  MIME patterns: " << o_stats.int_or("mime_patterns") << "\n";
            std::cout << "  Extensions:   " << o_stats.int_or("extensions") << "\n";
            std::cout << "  Categories:\n";
            const json::value_c *p_categories = o_stats.member("categories");
            if (nullptr != p_categories) {
                for (const auto &o_pair : p_categories->members()) {
                    std::cout << "    " << pad_right(mime::category_label(o_pair.first), 16)
                              << " " << static_cast<int>(o_pair.second.as_number()) << "\n";
                }
            }
        }
        return EXIT_OK;
    }
    if ("search" == s_action) {
        if (s_target.empty()) {
            std::cerr << "filetype catalog search: a QUERY is required. Pass a search query, "
                         "for example: filetype catalog search \"image editor\"\n";
            return EXIT_USAGE;
        }
        const auto o_results = o_catalog.search(s_target);
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("query", json::value_c::make_string(s_target));
            json::value_c o_applications = json::value_c::make_array();
            for (const auto &p_application : o_results) {
                o_applications.append_item(p_application->to_json());
            }
            o_document.set_member("applications", o_applications);
            print_json_document(o_document);
        } else {
            std::vector<std::vector<std::string>> o_rows;
            for (const auto &p_application : o_results) {
                o_rows.push_back({p_application->s_id, p_application->s_name,
                                  p_application->s_maturity,
                                  std::to_string(p_application->i_popularity),
                                  p_application->s_purpose});
            }
            std::cout << table_text({"Id", "Name", "Maturity", "Popularity", "Purpose"}, o_rows,
                                    {35, 26, 10, 10, 70});
        }
        return EXIT_OK;
    }
    if ("show" == s_action) {
        if (s_target.empty()) {
            std::cerr << "filetype catalog show: an ID is required. Pass an application ID, "
                         "for example: filetype catalog show org.gimp.GIMP\n";
            return EXIT_USAGE;
        }
        const auto p_application = o_catalog.get(s_target);
        if (!p_application) {
            std::cerr << "filetype catalog: no application " << s_target << "\n";
            return EXIT_FAILURE;
        }
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("application", p_application->to_json());
            print_json_document(o_document);
        } else {
            std::cout << p_application->s_name << " (" << p_application->s_id << ")\n";
            std::cout << "  Purpose:    " << p_application->s_purpose << "\n";
            for (const auto &o_cap : p_application->o_capabilities) {
                std::cout << "  " << o_cap.s_mime << " · " << o_cap.label() << " ("
                          << o_cap.s_support << ", " << o_cap.s_evidence << "): " << o_cap.s_detail
                          << "\n";
            }
            std::cout << "  Kind:       " << p_application->s_kind << "\n";
            std::cout << "  Maturity:   " << p_application->s_maturity << "\n";
            std::cout << "  Popularity: " << p_application->i_popularity << "\n";
            std::cout << "  Usefulness: " << p_application->s_usefulness << "\n";
            json::value_c o_handles = json::value_c::make_object();
            for (const char *s_key : {"mime", "extensions", "categories", "clues"}) {
                json::value_c o_array = json::value_c::make_array();
                auto o_found = p_application->o_handles.find(s_key);
                if (o_found != p_application->o_handles.end()) {
                    for (const std::string &s_item : o_found->second) {
                        o_array.append_item(json::value_c::make_string(s_item));
                    }
                }
                o_handles.set_member(s_key, o_array);
            }
            std::cout << "  Handles:    " << o_handles.to_text() << "\n";
            for (const auto &o_command : catalog::install_commands(*p_application)) {
                auto o_found = o_command.find("command");
                if (o_found != o_command.end()) {
                    std::cout << "  Install:    " << o_found->second << "\n";
                }
            }
        }
        return EXIT_OK;
    }
    if ("evidence" == s_action) {
        try {
            const catalog::capability_actions_c o_actions = catalog::capability_actions_c::load();
            const catalog::capability_evidence_c o_evidence =
                catalog::capability_evidence_c::load();
            const std::string s_application =
                b_application ? s_application_opt : s_target;
            const json::value_c o_report = o_evidence.evidence_report(
                o_catalog, o_actions, s_application, s_mime_opt, s_action_opt, s_as_of);
            if (b_json) {
                print_json_document(o_report);
            } else {
                const json::value_c *p_claims = o_report.member("claims");
                if (nullptr == p_claims || !p_claims->is_array() || p_claims->items().empty()) {
                    std::cout << "No matching evidence claims.\n";
                    return EXIT_OK;
                }
                for (const auto &o_claim : p_claims->items()) {
                    std::cout << o_claim.string_or("application") << " · "
                              << o_claim.string_or("mime") << " · "
                              << o_claim.string_or("action") << " — "
                              << o_claim.string_or("label") << "\n";
                    std::cout << "  Classification: " << o_claim.string_or("evidence")
                              << "; records: " << o_claim.int_or("record_count") << "\n";
                    if (const json::value_c *p_records = o_claim.member("records")) {
                        for (const auto &o_record : p_records->items()) {
                            std::cout << "  - " << o_record.string_or("id") << " ("
                                      << o_record.string_or("classification") << ", review "
                                      << o_record.string_or("review_status") << "): "
                                      << o_record.string_or("summary") << "\n";
                            if (const json::value_c *p_doc = o_record.member("documentation")) {
                                std::cout << "    Source: " << p_doc->string_or("title") << " — "
                                          << p_doc->string_or("publisher") << " ["
                                          << p_doc->string_or("section") << "] "
                                          << p_doc->string_or("url")
                                          << p_doc->string_or("reference") << "\n";
                            }
                            if (const json::value_c *p_ver = o_record.member("verification")) {
                                std::cout << "    Tested: " << p_ver->string_or("procedure")
                                          << " on " << p_ver->string_or("fixture") << " ("
                                          << p_ver->string_or("outcome") << ", "
                                          << p_ver->string_or("software_version") << ", "
                                          << p_ver->string_or("date") << ")\n";
                            }
                        }
                    }
                    if (o_claim.boolean_or("conflict", false)) {
                        std::cout << "  Flag: conflicting results\n";
                    }
                    if (o_claim.boolean_or("outdated", false)) {
                        std::cout << "  Flag: overdue review\n";
                    }
                    if (const json::value_c *p_missing = o_claim.member("missing_references")) {
                        if (!p_missing->items().empty()) {
                            std::cout << "  Flag: missing references\n";
                        }
                    }
                }
            }
        } catch (const catalog::catalog_error_c &o_error) {
            std::cerr << "filetype catalog evidence: " << o_error.what() << "\n";
            return EXIT_FAILURE;
        }
        return EXIT_OK;
    }
    if ("coverage" == s_action || "research" == s_action) {
        try {
            const catalog::capability_actions_c o_actions = catalog::capability_actions_c::load();
            const catalog::capability_evidence_c o_evidence =
                catalog::capability_evidence_c::load();
            const json::value_c o_report = o_evidence.coverage_report(
                o_catalog, o_actions, s_mime_opt, s_as_of,
                static_cast<int>(i_review_days));
            if ("research" == s_action) {
                auto o_research = json::value_c::make_object();
                o_research.set_member("mode", json::value_c::make_string("missing-evidence"));
                o_research.set_member("missing_evidence",
                                      *o_report.member("missing_evidence"));
                o_research.set_member("mime", json::value_c::make_string(s_mime_opt));
                if (b_missing_evidence) {
                    o_research.set_member("requested", json::value_c::make_string("missing-evidence"));
                }
                if (b_json) {
                    print_json_document(o_research);
                } else {
                    const json::value_c *p_missing = o_report.member("missing_evidence");
                    if (nullptr == p_missing || p_missing->items().empty()) {
                        std::cout << "No claims are missing recorded evidence.\n";
                    } else {
                        std::cout << "Claims needing evidence records:\n";
                        for (const auto &o_item : p_missing->items()) {
                            std::cout << "  - " << o_item.as_string() << "\n";
                        }
                    }
                }
                return EXIT_OK;
            }
            if (b_json) {
                print_json_document(o_report);
            } else {
                std::cout << "Evidence coverage for "
                          << (s_mime_opt.empty() ? "all MIME types" : s_mime_opt) << "\n";
                std::cout << "  Distinct claims:   " << o_report.int_or("distinct_claims") << "\n";
                std::cout << "  Records:           " << o_report.int_or("records") << "\n";
                std::cout << "  Documented claims: " << o_report.int_or("claims_with_documented_evidence")
                          << "\n";
                std::cout << "  Tested claims:     " << o_report.int_or("claims_with_tested_evidence")
                          << "\n";
                std::cout << "  Curated only:      " << o_report.int_or("curated_only_claims") << "\n";
                for (const char *s_key : {"missing_evidence", "conflicting_claims",
                                          "outdated_claims", "missing_references",
                                          "version_mismatches"}) {
                    const json::value_c *p_list = o_report.member(s_key);
                    std::cout << "  " << s_key << ": "
                              << (nullptr != p_list ? p_list->items().size() : 0) << "\n";
                    if (nullptr != p_list) {
                        for (const auto &o_item : p_list->items()) {
                            std::cout << "    - " << o_item.as_string() << "\n";
                        }
                    }
                }
            }
        } catch (const catalog::catalog_error_c &o_error) {
            std::cerr << "filetype catalog " << s_action << ": " << o_error.what() << "\n";
            return EXIT_FAILURE;
        }
        return EXIT_OK;
    }
    if ("validate" == s_action) {
        std::vector<std::string> o_errors = o_catalog.validate();
        try {
            const catalog::capability_evidence_c o_evidence =
                catalog::capability_evidence_c::load();
            const std::vector<std::string> o_evidence_errors =
                o_evidence.validate(o_catalog);
            o_errors.insert(o_errors.end(), o_evidence_errors.begin(),
                            o_evidence_errors.end());
        } catch (const catalog::catalog_error_c &o_error) {
            o_errors.push_back(o_error.what());
        }
        if (!o_errors.empty()) {
            if (b_json) {
                json::value_c o_document = json::value_c::make_object();
                o_document.set_member("valid", json::value_c::make_boolean(false));
                json::value_c o_array = json::value_c::make_array();
                for (const std::string &s_error : o_errors) {
                    o_array.append_item(json::value_c::make_string(s_error));
                }
                o_document.set_member("errors", o_array);
                print_json_document(o_document);
            }
            for (const std::string &s_error : o_errors) {
                std::cerr << s_error << "\n";
            }
            return EXIT_FAILURE;
        }
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("valid", json::value_c::make_boolean(true));
            o_document.set_member(
                "applications",
                json::value_c::make_int(o_catalog.application_count()));
            print_json_document(o_document);
        } else {
            const json::value_c o_stats = o_catalog.stats_json();
            std::cout << "Catalog valid: " << o_catalog.application_count() << " applications, "
                      << o_stats.int_or("mime_patterns") << " MIME patterns, "
                      << o_stats.int_or("extensions") << " extensions.\n";
        }
        return EXIT_OK;
    }
    std::cerr << "filetype catalog: unknown action " << s_action << "\n";
    return EXIT_USAGE;
}

int command_inspect(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    long long i_max_pages = inspect::PDF_INSPECT_DEFAULT_MAX_PAGES;
    bool b_max_pages = false;
    if (!parse_int_option(o_arguments, "--max-pages", i_max_pages, b_max_pages) ||
        (b_max_pages && 0 > i_max_pages)) {
        std::cerr << "filetype inspect: --max-pages needs a non-negative number. "
                     "Pass --max-pages 3, for example.\n";
        return EXIT_USAGE;
    }
    long long i_max_bytes = static_cast<long long>(inspect::PDF_INSPECT_DEFAULT_MAX_BYTES);
    bool b_max_bytes = false;
    if (!parse_int_option(o_arguments, "--max-bytes", i_max_bytes, b_max_bytes) ||
        (b_max_bytes && 0 >= i_max_bytes)) {
        std::cerr << "filetype inspect: --max-bytes needs a positive number.\n";
        return EXIT_USAGE;
    }
    std::string s_path;
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if ("--max-pages" == s_argument || "--max-bytes" == s_argument) {
                ++u_index;
                continue;
            }
            if (util::starts_with(s_argument, "--")) {
                continue;
            }
        }
        if (!s_path.empty()) {
            std::cerr << "filetype inspect: unexpected argument '" << s_argument
                      << "'. Pass one FILE, for example: filetype inspect report.pdf\n";
            return EXIT_USAGE;
        }
        s_path = s_argument;
    }
    if (s_path.empty()) {
        std::cerr << "filetype inspect: a FILE is required. Pass a PDF file, for example: "
                     "filetype inspect report.pdf\n";
        return EXIT_USAGE;
    }
    const identify::identification_o o_identification =
        identify::identify(s_path, mime::type_index_c::load());
    if (!o_identification.b_exists) {
        std::cerr << "filetype inspect: " << missing_reason(o_identification) << ": " << s_path
                  << "\n";
        return EXIT_FAILURE;
    }
    const inspect::inspection_o o_result =
        inspect::inspect_pdf(s_path, static_cast<int>(i_max_pages),
                             static_cast<std::size_t>(i_max_bytes));
    if (b_json) {
        json::value_c o_document = o_result.to_json();
        if ("application/pdf" != o_identification.s_mime && o_result.b_ok) {
            o_document.set_member("mime", json::value_c::make_string(o_identification.s_mime));
        }
        print_json_document(o_document);
    } else {
        std::cout << o_result.s_path << " (" << o_result.s_mime << ")\n";
        std::cout << "  Status:       " << o_result.s_status << "\n";
        std::cout << "  Pages:        " << o_result.i_pages << " total, "
                  << o_result.i_sampled_pages << " examined\n";
        if (!o_result.s_title.empty()) {
            std::cout << "  Title:        " << o_result.s_title << "\n";
        }
        if (!o_result.s_author.empty()) {
            std::cout << "  Author:       " << o_result.s_author << "\n";
        }
        if (!o_result.s_page_size.empty()) {
            std::cout << "  Page size:    " << o_result.s_page_size << "\n";
        }
        std::cout << "  Text layer:   " << o_result.s_text_layer << " (" << o_result.s_text_scope
                  << ")\n";
        std::cout << "  Text pages:   " << o_result.i_text_pages << ", image pages: "
                  << o_result.i_image_pages << "\n";
        std::cout << "  Forms:        " << (o_result.b_has_forms ? "present" : "absent") << "\n";
        std::cout << "  Annotations:  " << o_result.i_annotations << "\n";
        std::cout << "  Images:       " << o_result.i_images << " embedded image(s)\n";
        for (const std::string &s_note : o_result.o_notes) {
            std::cout << "  Note:         " << s_note << "\n";
        }
        if (!o_result.s_error.empty()) {
            std::cout << "  Error:        " << o_result.s_error << "\n";
        }
    }
    if (!o_result.b_ok || "error" == o_result.s_status) {
        return EXIT_FAILURE;
    }
    return EXIT_OK;
}

int command_capabilities(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_refresh = parse_flag(o_arguments, "--refresh");
    (void)b_refresh;
    const bool b_write_results = parse_flag(o_arguments, "--write-results");
    bool b_mime = false;
    bool b_results = false;
    bool b_fixtures = false;
    bool b_expectations = false;
    const std::string s_mime = option_value(o_arguments, "--mime", b_mime);
    const std::string s_results = option_value(o_arguments, "--results", b_results);
    const std::string s_fixtures = option_value(o_arguments, "--fixtures", b_fixtures);
    const std::string s_expectations = option_value(o_arguments, "--expectations", b_expectations);
    if (b_mime && !mime::is_valid_mime(s_mime)) {
        std::cerr << "filetype capabilities: invalid MIME type. Pass --mime application/pdf.\n";
        return EXIT_USAGE;
    }
    std::vector<std::string> o_positional;
    bool b_options_done = false;
    for (std::size_t u_index = 0; u_index < o_arguments.size(); ++u_index) {
        const std::string &s_argument = o_arguments[u_index];
        if (!b_options_done) {
            if ("--" == s_argument) {
                b_options_done = true;
                continue;
            }
            if (util::starts_with(s_argument, "--")) {
                if (std::string::npos == s_argument.find('=') &&
                    ("--mime" == s_argument || "--results" == s_argument ||
                     "--fixtures" == s_argument || "--expectations" == s_argument) &&
                    u_index + 1 < o_arguments.size()) {
                    ++u_index;
                }
                continue;
            }
        }
        o_positional.push_back(s_argument);
    }
    const std::string s_action = o_positional.empty() ? "" : o_positional[0];
    if (1 < o_positional.size()) {
        std::cerr << "filetype capabilities: unexpected argument '" << o_positional[1]
                  << "'. Pass one action: discover, status, or verify.\n";
        return EXIT_USAGE;
    }
    if ("discover" != s_action && "status" != s_action && "verify" != s_action) {
        std::cerr << "filetype capabilities: an action is required. Pass discover, status, or "
                     "verify.\n";
        return EXIT_USAGE;
    }
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    const catalog::capability_actions_c o_actions = catalog::capability_actions_c::load();
    auto write_report = [](const std::string &s_path, const json::value_c &o_report) {
        const std::string s_parent = util::dirname(s_path);
        if (!s_parent.empty()) {
            ::mkdir(s_parent.c_str(), 0755);
        }
        return util::write_text_atomic(s_path, o_report.to_text() + "\n", 0644);
    };
    if ("discover" == s_action || "status" == s_action) {
        const json::value_c o_report =
            "discover" == s_action
                ? discovery::discover_capabilities(o_catalog, o_actions, s_mime, true)
                : discovery::capability_status(o_catalog, o_actions, s_mime);
        const std::string s_file = b_results ? s_results : (b_write_results
                                                                 ? std::string("dataflow.out/capability-results/local-observations.json")
                                                                 : std::string());
        json::value_c o_output = o_report;
        if (!s_file.empty()) {
            write_report(s_file, o_report);
            o_output.set_member("results_file", json::value_c::make_string(s_file));
        }
        if (b_json) {
            print_json_document(o_output);
        } else {
            std::cout << "Local capabilities"
                      << (s_mime.empty() ? "" : " for " + s_mime) << " (" << s_action << ")\n";
            std::cout << "  Available:   " << o_output.int_or("available") << "\n";
            std::cout << "  Unavailable: " << o_output.int_or("unavailable") << "\n";
            std::cout << "  Unknown:     " << o_output.int_or("unknown") << "\n";
            if (o_output.member("not_discovered")) {
                std::cout << "  Not yet discovered: " << o_output.int_or("not_discovered") << "\n";
            }
            if (const json::value_c *p_observations = o_output.member("observations")) {
                for (const auto &o_item : p_observations->items()) {
                    std::cout << "  - " << o_item.string_or("application") << " · "
                              << o_item.string_or("action") << ": "
                              << o_item.string_or("status") << " — "
                              << o_item.string_or("summary") << "\n";
                }
            }
        }
        return EXIT_OK;
    }
    // verify
    if (!s_mime.empty() && "application/pdf" != s_mime) {
        std::cerr << "filetype capabilities verify: only application/pdf fixtures are recorded. "
                     "Pass --mime application/pdf or omit --mime.\n";
        return EXIT_USAGE;
    }
    const std::string s_file =
        b_results ? s_results
                  : (b_write_results
                         ? std::string("dataflow.out/capability-results/verification-report.json")
                         : std::string());
    const json::value_c o_report = catalog::verify_pdf_capabilities(
        o_catalog, o_actions, s_fixtures, s_expectations, s_file);
    if (b_json) {
        print_json_document(o_report);
    } else {
        std::cout << "PDF capability verification\n";
        std::cout << "  Passed:       " << o_report.int_or("passed") << "\n";
        std::cout << "  Partial:      " << o_report.int_or("partial") << "\n";
        std::cout << "  Failed:       " << o_report.int_or("failed") << "\n";
        std::cout << "  Unavailable:  " << o_report.int_or("unavailable") << "\n";
        std::cout << "  Inconclusive: " << o_report.int_or("inconclusive") << "\n";
        if (const json::value_c *p_checks = o_report.member("checks")) {
            for (const auto &o_check : p_checks->items()) {
                std::cout << "  - " << o_check.string_or("application") << " · "
                          << o_check.string_or("action") << " · "
                          << o_check.string_or("utility") << " · "
                          << o_check.string_or("fixture") << ": "
                          << o_check.string_or("outcome") << " — "
                          << o_check.string_or("observation") << "\n";
            }
        }
    }
    if (0 < o_report.int_or("failed")) {
        return EXIT_FAILURE;
    }
    return EXIT_OK;
}

int command_about_history(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_clear = parse_flag(o_arguments, "--clear");
    long long i_limit = 0;
    bool b_limit_present = false;
    if (!parse_int_option(o_arguments, "--limit", i_limit, b_limit_present)) {
        std::cerr << "filetype about-history: invalid --limit\n";
        return EXIT_USAGE;
    }
    if (i_limit < 0) {
        std::cerr << "filetype about-history: --limit must be non-negative\n";
        return EXIT_USAGE;
    }
    if (b_clear && b_limit_present) {
        std::cerr << "filetype about-history: --clear removes all entries. "
                     "Use --limit without --clear to list entries. History unchanged.\n";
        return EXIT_USAGE;
    }
    if (b_clear) {
        json::value_c o_history = json::value_c::make_object();
        o_history.set_member("version", json::value_c::make_int(1));
        o_history.set_member("sites", json::value_c::make_object());
        if (!about::save_history(o_history)) {
            std::cerr << "filetype about-history: cannot write " << about::state_path() << "\n";
            return EXIT_FAILURE;
        }
        if (b_json) {
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("cleared", json::value_c::make_boolean(true));
            o_document.set_member("path", json::value_c::make_string(about::state_path()));
            o_document.set_member("history", json::value_c::make_array());
            print_json_document(o_document);
        } else {
            std::cout << "Cleared the About history: " << about::state_path() << "\n";
        }
        return EXIT_OK;
    }
    std::vector<json::value_c> o_entries = about::history_entries();
    if (0 < i_limit && static_cast<std::size_t>(i_limit) < o_entries.size()) {
        o_entries.resize(static_cast<std::size_t>(i_limit));
    }
    if (b_json) {
        json::value_c o_document = json::value_c::make_object();
        o_document.set_member("path", json::value_c::make_string(about::state_path()));
        json::value_c o_history = json::value_c::make_array();
        for (const json::value_c &o_entry : o_entries) {
            o_history.append_item(o_entry);
        }
        o_document.set_member("history", o_history);
        o_document.set_member("count", json::value_c::make_int(o_entries.size()));
        print_json_document(o_document);
        return EXIT_OK;
    }
    if (o_entries.empty()) {
        std::cout << "No About visits recorded yet (" << about::state_path() << ").\n";
        return EXIT_OK;
    }
    std::vector<std::vector<std::string>> o_rows;
    for (const json::value_c &o_entry : o_entries) {
        o_rows.push_back({o_entry.string_or("last_checked"),
                          o_entry.boolean_or("ok", false) ? "ok" : "failed", o_entry.string_or("url")});
    }
    std::cout << table_text({"Checked", "Status", "URL"}, o_rows, {12, 8, 90});
    std::cout << "History: " << about::state_path() << "\n";
    return EXIT_OK;
}

int command_types(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    bool b_mime_present = false;
    const std::string s_mime = option_value(o_arguments, "--mime", b_mime_present);
    bool b_ext_present = false;
    std::string s_extension = option_value(o_arguments, "--ext", b_ext_present);
    if (!b_ext_present) {
        s_extension = option_value(o_arguments, "--extension", b_ext_present);
    }
    if (b_mime_present && (s_mime.empty() || util::starts_with(s_mime, "-"))) {
        std::cerr << "filetype types: --mime requires a MIME type\n";
        return EXIT_USAGE;
    }
    if (b_mime_present && !mime::is_valid_mime(s_mime)) {
        std::cerr << "filetype types: invalid MIME type " << s_mime << "\n";
        return EXIT_USAGE;
    }
    if (b_ext_present && (s_extension.empty() || util::starts_with(s_extension, "-"))) {
        std::cerr << "filetype types: --ext requires an extension\n";
        return EXIT_USAGE;
    }
    if (b_mime_present && b_ext_present) {
        std::cerr << "filetype types: --mime and --ext cannot be combined\n";
        return EXIT_USAGE;
    }
    long long i_limit = 0;
    bool b_limit_present = false;
    if (!parse_int_option(o_arguments, "--limit", i_limit, b_limit_present)) {
        std::cerr << "filetype types: invalid --limit\n";
        return EXIT_USAGE;
    }
    if (i_limit < 0) {
        std::cerr << "filetype types: --limit must be non-negative\n";
        return EXIT_USAGE;
    }
    const mime::type_index_c o_index = mime::type_index_c::load();
    if (b_mime_present && !s_mime.empty()) {
        const std::string s_canonical = o_index.canonical(s_mime);
        const std::vector<std::string> o_aliases = o_index.aliases_for(s_canonical);
        const std::vector<std::string> o_parents = o_index.ancestors(s_canonical);
        const std::vector<std::string> o_extensions = o_index.extensions_for(s_canonical);
        if (b_json) {
            json::value_c o_info = json::value_c::make_object();
            o_info.set_member("mime", json::value_c::make_string(s_canonical));
            o_info.set_member("description",
                              json::value_c::make_string(o_index.description(s_canonical)));
            o_info.set_member("category",
                              json::value_c::make_string(o_index.category(s_canonical)));
            json::value_c o_alias_array = json::value_c::make_array();
            for (const std::string &s_alias : o_aliases) {
                o_alias_array.append_item(json::value_c::make_string(s_alias));
            }
            o_info.set_member("aliases", o_alias_array);
            json::value_c o_parent_array = json::value_c::make_array();
            for (const std::string &s_parent : o_parents) {
                o_parent_array.append_item(json::value_c::make_string(s_parent));
            }
            o_info.set_member("parents", o_parent_array);
            json::value_c o_extension_array = json::value_c::make_array();
            for (const std::string &s_item : o_extensions) {
                o_extension_array.append_item(json::value_c::make_string(s_item));
            }
            o_info.set_member("extensions", o_extension_array);
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("type", o_info);
            print_json_document(o_document);
        } else {
            std::cout << pad_right("mime", 12) << " " << s_canonical << "\n";
            std::cout << pad_right("description", 12) << " "
                      << o_index.description(s_canonical) << "\n";
            std::cout << pad_right("category", 12) << " " << o_index.category(s_canonical)
                      << "\n";
            std::cout << pad_right("aliases", 12) << " " << util::join(o_aliases, ", ") << "\n";
            std::cout << pad_right("parents", 12) << " " << util::join(o_parents, ", ") << "\n";
            std::cout << pad_right("extensions", 12) << " " << util::join(o_extensions, ", ")
                      << "\n";
        }
        return EXIT_OK;
    }
    if (b_ext_present && !s_extension.empty()) {
        mime::glob_match_o o_match;
        if (!o_index.lookup_extension_name(s_extension, o_match)) {
            std::cerr << "filetype types: no type for extension " << s_extension << "\n";
            return EXIT_FAILURE;
        }
        std::vector<mime::glob_match_o> o_alternatives;
        const std::vector<mime::glob_match_o> o_all =
            o_index.lookup_extension("name." + o_match.s_extension);
        for (std::size_t u_index = 1; u_index < o_all.size(); ++u_index) {
            o_alternatives.push_back(o_all[u_index]);
        }
        if (b_json) {
            json::value_c o_extension_value = json::value_c::make_object();
            o_extension_value.set_member("extension",
                                         json::value_c::make_string(o_match.s_extension));
            o_extension_value.set_member("mime", json::value_c::make_string(o_match.s_mime));
            o_extension_value.set_member("description",
                                         json::value_c::make_string(o_match.s_description));
            json::value_c o_alternatives_value = json::value_c::make_array();
            for (const mime::glob_match_o &o_item : o_alternatives) {
                json::value_c o_object = json::value_c::make_object();
                o_object.set_member("mime", json::value_c::make_string(o_item.s_mime));
                o_object.set_member("description",
                                    json::value_c::make_string(o_item.s_description));
                o_alternatives_value.append_item(o_object);
            }
            o_extension_value.set_member("alternatives", o_alternatives_value);
            json::value_c o_document = json::value_c::make_object();
            o_document.set_member("extension", o_extension_value);
            print_json_document(o_document);
        } else {
            std::cout << "." << o_match.s_extension << "  " << o_match.s_mime << "  "
                      << o_match.s_description << "\n";
        }
        return EXIT_OK;
    }
    struct extension_entry_o {
        std::string s_extension;
        std::string s_mime;
    };
    std::vector<extension_entry_o> o_entries;
    for (const auto &o_pair : o_index.extension_map()) {
        if (o_pair.second.empty()) {
            continue;
        }
        o_entries.push_back({o_pair.first, o_pair.second[0]});
    }
    std::sort(o_entries.begin(), o_entries.end(),
              [](const extension_entry_o &o_left, const extension_entry_o &o_right) {
                  return o_left.s_extension < o_right.s_extension;
              });
    const std::size_t u_limit =
        (0 < i_limit) ? std::min(o_entries.size(), static_cast<std::size_t>(i_limit))
                      : o_entries.size();
    o_entries.resize(u_limit);
    if (b_json) {
        json::value_c o_document = json::value_c::make_object();
        json::value_c o_types = json::value_c::make_array();
        for (const extension_entry_o &o_entry : o_entries) {
            json::value_c o_item = json::value_c::make_object();
            o_item.set_member("extension", json::value_c::make_string(o_entry.s_extension));
            o_item.set_member("mime", json::value_c::make_string(o_entry.s_mime));
            o_item.set_member("description",
                              json::value_c::make_string(o_index.description(o_entry.s_mime)));
            o_types.append_item(o_item);
        }
        o_document.set_member("types", o_types);
        o_document.set_member("total", json::value_c::make_int(o_index.type_count()));
        o_document.set_member("extensions",
                              json::value_c::make_int(o_index.extension_count()));
        print_json_document(o_document);
    } else {
        std::vector<std::vector<std::string>> o_rows;
        for (const extension_entry_o &o_entry : o_entries) {
            o_rows.push_back({"." + o_entry.s_extension, o_entry.s_mime,
                              o_index.description(o_entry.s_mime)});
        }
        std::cout << table_text({"Extension", "MIME type", "Description"}, o_rows,
                                {14, 48, 60});
        std::cout << o_index.type_count() << " MIME types, " << o_index.extension_count()
                  << " extensions, " << o_index.globs().size() << " glob rules.\n";
    }
    return EXIT_OK;
}

int command_doctor(const std::vector<std::string> &o_arguments) {
    const bool b_json = parse_flag(o_arguments, "--json");
    const mime::type_index_c o_index = mime::type_index_c::load();
    const desktop::application_index_c o_installed(o_index, false);
    std::string s_catalog_error;
    int i_catalog_count = 0;
    bool b_catalog_ok = true;
    try {
        i_catalog_count = catalog::application_catalog_c::load().application_count();
    } catch (const catalog::catalog_error_c &o_error) {
        b_catalog_ok = false;
        s_catalog_error = o_error.what();
    }
    const integration::handler_status_o o_status =
        integration::handler_status(o_index, o_installed);
    struct check_o {
        std::string s_name;
        std::string s_status;
        std::string s_detail;
    };
    std::vector<check_o> o_checks;
    auto add_check = [&o_checks](const std::string &s_name, bool b_ok,
                                 const std::string &s_detail, bool b_warn = false) {
        o_checks.push_back({s_name, b_ok ? "PASS" : (b_warn ? "WARN" : "FAIL"), s_detail});
    };
    const std::string s_file_program = util::find_in_path("file");
    add_check("file utility", !s_file_program.empty(),
              s_file_program.empty()
                  ? "not found; identification falls back to the name"
                  : s_file_program);
    add_check("MIME database", 0 < o_index.type_count(),
              std::to_string(o_index.type_count()) + " types, " +
                  std::to_string(o_index.extension_count()) + " extensions");
    add_check("desktop entries", !o_installed.entries().empty(),
              std::to_string(o_installed.entries().size()) + " applications");
    add_check("catalog", b_catalog_ok,
              b_catalog_ok ? (std::to_string(i_catalog_count) + " applications")
                           : s_catalog_error);
    add_check("GTK4", gtk_chooser_available(),
              gtk_chooser_available() ? "GTK4 available"
                                      : "GTK4 unavailable; the command line still works",
              true);
    add_check("libadwaita", false, "libadwaita unavailable; plain GTK4 is used", true);
    add_check("Nautilus extension", o_status.b_nautilus_available,
              o_status.b_nautilus_available
                  ? "Nautilus extension available"
                  : "Nautilus extension is not built; use Open With or the command line",
              true);
    add_check("handler", o_status.b_installed,
              std::to_string(o_status.i_defaults_owned) + " defaults owned, " +
                  std::to_string(o_status.i_unhandled_types) + " types still unhandled",
              true);
    if (0 < o_status.i_unhandled_types && o_status.b_installed) {
        o_checks.push_back(
            {"coverage", "WARN",
             std::to_string(o_status.i_unhandled_types) +
                 " known types still have no installed handler; the chooser covers them"});
    }
    bool b_ok = true;
    for (const check_o &o_check : o_checks) {
        if ("FAIL" == o_check.s_status) {
            b_ok = false;
        }
    }
    if (b_json) {
        json::value_c o_document = json::value_c::make_object();
        json::value_c o_array = json::value_c::make_array();
        for (const check_o &o_check : o_checks) {
            json::value_c o_item = json::value_c::make_object();
            o_item.set_member("check", json::value_c::make_string(o_check.s_name));
            o_item.set_member("status", json::value_c::make_string(o_check.s_status));
            o_item.set_member("detail", json::value_c::make_string(o_check.s_detail));
            o_array.append_item(o_item);
        }
        o_document.set_member("checks", o_array);
        o_document.set_member("ok", json::value_c::make_boolean(b_ok));
        print_json_document(o_document);
    } else {
        for (const check_o &o_check : o_checks) {
            std::cout << pad_right(o_check.s_status, 4) << "  "
                      << pad_right(o_check.s_name, 20) << " " << o_check.s_detail << "\n";
        }
    }
    return b_ok ? EXIT_OK : EXIT_FAILURE;
}

void print_catalog_enrich_help() {
    std::cout << "usage: filetype catalog-enrich [--status] [--dry-run] [--json]\n"
                 "                               [--source flathub|debian] [--catalog PATH]\n"
                 "                               [--state PATH] [--limit N | --no-limit]\n"
                 "                               [--older-than day|week|month|any]\n"
                 "                               [--workers N|full]\n"
                 "\n"
                 "Fill missing homepages in the application catalog from Flathub or Debian.\n"
                 "Every run except --status uses the network.\n"
                 "\n"
                 "Options:\n"
                 "  --status          report the catalog size, age, and check counts (no network)\n"
                 "  --dry-run         check entries without writing the catalog or check record\n"
                 "  --source NAME     flathub (default) or debian\n"
                 "  --catalog PATH    catalog file to read and update (default: shipped catalog)\n"
                 "  --state PATH      check record file (default: in the user cache directory)\n"
                 "  --limit N         check at most N entries (default: 50)\n"
                 "  --no-limit        check every eligible entry\n"
                 "  --older-than AGE  recheck entries last checked longer ago than AGE:\n"
                 "                    day, week (default), month, or any\n"
                 "  --workers N|full  concurrent requests (default: 16, at most 256);\n"
                 "                    full runs one request per entry in each batch of 25\n"
                 "  --json            print the report as JSON\n"
                 "\n"
                 "Example:\n"
                 "  filetype catalog-enrich --status\n"
                 "  filetype catalog-enrich --dry-run --limit 10\n";
}

int command_catalog_enrich(const std::vector<std::string> &o_arguments) {
    if (parse_flag(o_arguments, "--help") || parse_flag(o_arguments, "-h")) {
        print_catalog_enrich_help();
        return EXIT_OK;
    }
    const bool b_json = parse_flag(o_arguments, "--json");
    const bool b_dry_run = parse_flag(o_arguments, "--dry-run");
    bool b_source_present = false;
    const std::string s_source = option_value(o_arguments, "--source", b_source_present);
    std::string s_source_name = "flathub";
    if (b_source_present) {
        if (s_source.empty()) {
            std::cerr << "filetype catalog-enrich: --source needs a value. Pass --source flathub "
                         "or --source debian.\n";
            return EXIT_USAGE;
        }
        if ("flathub" != s_source && "debian" != s_source) {
            std::cerr << "filetype catalog-enrich: unknown --source " << s_source
                      << ". Pass --source flathub or --source debian.\n";
            return EXIT_USAGE;
        }
        s_source_name = s_source;
    }
    bool b_catalog_present = false;
    bool b_catalog_inline = false;
    std::string s_catalog =
        option_value(o_arguments, "--catalog", b_catalog_present, &b_catalog_inline);
    if (b_catalog_present &&
        (s_catalog.empty() || (!b_catalog_inline && util::starts_with(s_catalog, "-")))) {
        std::cerr << "filetype catalog-enrich: --catalog needs a path. Pass --catalog PATH, "
                     "such as --catalog sources/data/application-catalog.json.\n";
        return EXIT_USAGE;
    }
    constexpr long long i_workers_maximum = 256;
    long long i_workers = 16;
    bool b_workers_present = false;
    bool b_workers_given = false;
    const std::string s_workers = option_value(o_arguments, "--workers", b_workers_given);
    if (b_workers_given && "full" == s_workers) {
        i_workers = i_workers_maximum;
    } else if (!parse_int_option(o_arguments, "--workers", i_workers, b_workers_present)) {
        std::cerr << "filetype catalog-enrich: --workers needs a number or full. Pass "
                     "--workers 16, or --workers full.\n";
        return EXIT_USAGE;
    }
    if (1 > i_workers) {
        std::cerr << "filetype catalog-enrich: --workers must be at least 1. Pass --workers 16, "
                     "or --workers full.\n";
        return EXIT_USAGE;
    }
    if (i_workers > i_workers_maximum) {
        std::cerr << "filetype catalog-enrich: --workers must be at most 256. Pass --workers 256, "
                     "or --workers full.\n";
        return EXIT_USAGE;
    }
    long long i_limit = 50;
    bool b_limit_present = false;
    if (!parse_int_option(o_arguments, "--limit", i_limit, b_limit_present)) {
        std::cerr << "filetype catalog-enrich: --limit needs a number. Pass --limit 50, or "
                     "--no-limit to check every entry.\n";
        return EXIT_USAGE;
    }
    const bool b_no_limit = parse_flag(o_arguments, "--no-limit");
    if (b_limit_present && b_no_limit) {
        std::cerr << "filetype catalog-enrich: --limit and --no-limit cannot be combined. Pass "
                     "one of them.\n";
        return EXIT_USAGE;
    }
    if (b_no_limit) {
        i_limit = 0;
    } else if (1 > i_limit) {
        std::cerr << "filetype catalog-enrich: --limit must be at least 1. Pass --limit 50, or "
                     "--no-limit to check every entry.\n";
        return EXIT_USAGE;
    }
    bool b_older_present = false;
    const std::string s_older = option_value(o_arguments, "--older-than", b_older_present);
    long long i_older_than_seconds = 7 * 86400;
    if (b_older_present) {
        if ("day" == s_older) {
            i_older_than_seconds = 86400;
        } else if ("week" == s_older) {
            i_older_than_seconds = 7 * 86400;
        } else if ("month" == s_older) {
            i_older_than_seconds = 30 * 86400;
        } else if ("any" == s_older) {
            i_older_than_seconds = 0;
        } else {
            std::cerr << "filetype catalog-enrich: --older-than must be day, week, month, or any. "
                         "Pass --older-than day, for example.\n";
            return EXIT_USAGE;
        }
    }
    if (!b_catalog_present) {
        const char *s_env = std::getenv("FILETYPE_CATALOG_FILE");
        if (nullptr != s_env && '\0' != s_env[0]) {
            s_catalog = s_env;
        } else {
            const std::string s_executable = util::executable_path();
            const std::string s_directory = util::dirname(s_executable);
            const std::vector<std::string> o_candidates = {
                s_directory + "/../../../sources/data/application-catalog.json",
                s_directory + "/../../../../sources/data/application-catalog.json",
                std::string("sources/data/application-catalog.json")};
            for (const std::string &s_candidate : o_candidates) {
                if (util::path_is_file(s_candidate)) {
                    s_catalog = util::path_normalize(s_candidate);
                    break;
                }
            }
        }
    }
    if (!s_catalog.empty()) {
        s_catalog = util::expand_user(s_catalog);
    }
    if (s_catalog.empty()) {
        std::cerr << "filetype catalog-enrich: no catalog file was found. Pass --catalog PATH "
                     "to a catalog file.\n";
        return EXIT_FAILURE;
    }
    bool b_state_present = false;
    bool b_state_inline = false;
    std::string s_state =
        option_value(o_arguments, "--state", b_state_present, &b_state_inline);
    if (b_state_present &&
        (s_state.empty() || (!b_state_inline && util::starts_with(s_state, "-")))) {
        std::cerr << "filetype catalog-enrich: --state needs a path. Pass --state PATH, such as "
                     "--state ~/catalog-checks.json.\n";
        return EXIT_USAGE;
    }
    if (!b_state_present) {
        s_state = paths::cache_dir() + "/catalog-enrich-checks.json";
    }
    s_state = util::expand_user(s_state);
    const bool b_debian = "debian" == s_source_name;
    if (parse_flag(o_arguments, "--status")) {
        try {
            const json::value_c o_status = enrich::catalog_status(s_catalog, b_debian, s_state);
            if (b_json) {
                print_json_document(o_status);
                return EXIT_OK;
            }
            const json::value_c *p_source = o_status.member("source");
            const json::value_c *p_state = o_status.member("state");
            std::cout << "catalog: " << o_status.string_or("path") << " ("
                      << o_status.int_or("bytes") << " bytes, " << o_status.int_or("entries")
                      << " entries)\n";
            std::cout << "catalog age: " << o_status.int_or("catalog_age_days") << " days\n";
            std::cout << "homepages: " << o_status.int_or("homepages_present") << " present, "
                      << o_status.int_or("homepages_missing") << " missing\n";
            std::cout << p_source->string_or("name") << ": " << p_source->int_or("eligible")
                      << " eligible; never checked " << p_source->int_or("never_checked")
                      << "; checked within a day " << p_source->int_or("checked_within_day")
                      << ", within a week " << p_source->int_or("checked_within_week")
                      << ", within a month " << p_source->int_or("checked_within_month")
                      << ", older " << p_source->int_or("checked_older") << "\n";
            std::cout << "check state: " << p_state->string_or("path") << " ("
                      << p_state->int_or("records") << " records)\n";
            return EXIT_OK;
        } catch (const std::exception &o_error) {
            std::cerr << "filetype catalog-enrich: " << o_error.what() << "\n";
            return EXIT_FAILURE;
        }
    }
    try {
        enrich::enrich_options_c o_options;
        o_options.i_workers = static_cast<int>(i_workers);
        o_options.b_dry_run = b_dry_run;
        o_options.s_state_path = s_state;
        o_options.i_limit = i_limit;
        o_options.i_older_than_seconds = i_older_than_seconds;
        const json::value_c o_report = enrich::enrich_catalog(s_catalog, b_debian, o_options);
        if (b_json) {
            print_json_document(o_report);
        } else {
            std::cout << "catalog-enrich: " << o_report.int_or("found") << "/"
                      << o_report.int_or("candidates") << " homepages found"
                      << (b_dry_run ? " (dry run)" : "") << "\n";
            const json::value_c *p_homepages = o_report.member("homepages");
            if (nullptr != p_homepages) {
                for (const auto &o_pair : p_homepages->members()) {
                    std::cout << "  " << o_pair.first << ": " << o_pair.second.as_string()
                              << "\n";
                }
            }
            const json::value_c *p_failed = o_report.member("failed");
            if (nullptr != p_failed && !p_failed->items().empty()) {
                std::vector<std::string> o_failed;
                for (const json::value_c &o_item : p_failed->items()) {
                    o_failed.push_back(o_item.as_string());
                }
                std::cout << "  no homepage found: " << util::join(o_failed, ", ") << "\n";
            }
            const json::value_c *p_unreachable = o_report.member("unreachable");
            if (nullptr != p_unreachable && !p_unreachable->items().empty()) {
                std::cout << "  " << p_unreachable->items().size()
                          << " of these gave no answer; the next run tries them again\n";
            }
        }
        return EXIT_OK;
    } catch (const std::exception &o_error) {
        std::cerr << "filetype catalog-enrich: " << o_error.what() << "\n";
        return EXIT_FAILURE;
    }
}

int command_catalog_export(const std::vector<std::string> &o_arguments) {
    const bool b_fail_missing = parse_flag(o_arguments, "--fail-on-missing");
    const mime::type_index_c o_index = mime::type_index_c::load();
    const desktop::application_index_c o_installed(o_index, false);
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    const std::vector<std::string> o_types = integration::handler_mime_types(o_index);
    long long i_unhandled = 0;
    std::vector<std::string> o_without_suggestion;
    for (const std::string &s_mime : o_types) {
        const bool b_usable = !o_installed.for_mime(s_mime, false).empty();
        if (!b_usable) {
            ++i_unhandled;
        }
        const std::vector<std::string> o_extensions = o_index.extensions_for(s_mime);
        const std::string s_extension = o_extensions.empty() ? "" : o_extensions[0];
        const auto o_suggestions = o_catalog.matches(
            s_mime, s_extension, o_index.category(s_mime), &o_index);
        if (!b_usable && o_suggestions.empty()) {
            o_without_suggestion.push_back(s_mime);
        }
    }
    std::map<std::string, int> o_category_counts;
    for (const auto &o_pair : o_index.types()) {
        o_category_counts[o_index.category(o_pair.first)]++;
    }
    json::value_c o_report = json::value_c::make_object();
    o_report.set_member("schema", json::value_c::make_int(1));
    const std::time_t o_now = std::time(nullptr);
    struct tm o_local;
    ::localtime_r(&o_now, &o_local);
    char s_time[64];
    std::strftime(s_time, sizeof(s_time), "%Y-%m-%dT%H:%M:%S%z", &o_local);
    o_report.set_member("generated_at", json::value_c::make_string(s_time));
    o_report.set_member("version", json::value_c::make_string(version::version_string()));
    o_report.set_member("types", json::value_c::make_int(o_index.type_count()));
    o_report.set_member("extensions", json::value_c::make_int(o_index.extension_count()));
    o_report.set_member("globs", json::value_c::make_int(o_index.globs().size()));
    json::value_c o_categories = json::value_c::make_object();
    for (const auto &o_pair : o_category_counts) {
        o_categories.set_member(o_pair.first, json::value_c::make_int(o_pair.second));
    }
    o_report.set_member("categories", o_categories);
    o_report.set_member("catalog", o_catalog.stats_json());
    o_report.set_member("installed_applications",
                        json::value_c::make_int(o_installed.entries().size()));
    o_report.set_member("unhandled_types", json::value_c::make_int(i_unhandled));
    o_report.set_member("handler_types", json::value_c::make_int(o_types.size()));
    o_report.set_member("types_without_suggestion",
                        json::value_c::make_int(o_without_suggestion.size()));
    json::value_c o_examples = json::value_c::make_array();
    for (std::size_t u_index = 0; u_index < o_without_suggestion.size() && 20 > u_index;
         ++u_index) {
        o_examples.append_item(json::value_c::make_string(o_without_suggestion[u_index]));
    }
    o_report.set_member("types_without_suggestion_examples", o_examples);
    json::value_c o_sources = json::value_c::make_array();
    for (const std::string &s_source : o_index.source_files()) {
        o_sources.append_item(json::value_c::make_string(s_source));
    }
    o_report.set_member("sources", o_sources);
    std::cout << o_report.to_text() << '\n';
    if (b_fail_missing && !o_without_suggestion.empty()) {
        std::cerr << "catalog-export: " << o_without_suggestion.size()
                  << " known types have no installed or suggested application\n";
        return EXIT_FAILURE;
    }
    return EXIT_OK;
}

void print_help() {
    std::cout << "usage: filetype [--json] [--version] [--help] <command> [arguments]\n"
                 "\n"
                 "commands:\n"
                 "  identify       identify files and list the applications that can open them\n"
                 "  apps           list installed and suggested applications for a file or type\n"
                 "                 --actions lists tasks; --action NAME compares matching tools\n"
                 "                 --compare IDS compares selected tools for a file\n"
                 "  inspect        inspect a PDF's properties and text-layer scope\n"
                 "  capabilities   discover, show, or verify local capabilities\n"
                 "  open           open a file with the default or a named application\n"
                 "  choose         open the graphical chooser\n"
                 "  handle         the desktop entry point; what double-click runs\n"
                 "  scan           find files no installed application can open\n"
                 "  handler        show, install, or remove the file type handler\n"
                 "  types          describe an extension or MIME type\n"
                 "  catalog        show, search, validate, or report evidence/coverage\n"
                 "  catalog-enrich fill missing catalog homepages (see catalog-enrich --help)\n"
                 "  catalog-export export the catalog for other tools\n"
                 "  about-history  list the About sites visited\n"
                 "  doctor         check this machine's file type setup\n"
                 "  version        print the build-time version\n"
                 "\n"
                 "example:\n"
                 "  filetype identify notes.txt\n";
}

void print_usage_error() {
    std::cerr << "usage: filetype [--json] [--version] [--help] <command> [arguments]\n"
                 "Run filetype --help to list every command.\n";
}

}  // namespace

int run_cli(int i_argc, char **p_argv) {
    std::vector<std::string> o_arguments;
    for (int i_index = 1; i_index < i_argc; ++i_index) {
        o_arguments.emplace_back(p_argv[i_index]);
    }
    if (o_arguments.empty()) {
        print_usage_error();
        return EXIT_USAGE;
    }
    bool b_command_seen = false;
    for (const std::string &s_argument : o_arguments) {
        if ("--" == s_argument) {
            break;
        }
        if ("--version" == s_argument) {
            std::cout << version::version_line("filetype") << "\n";
            return EXIT_OK;
        }
        if (!b_command_seen && !s_argument.empty() && '-' != s_argument[0]) {
            b_command_seen = true;
        }
        if (!b_command_seen && ("--help" == s_argument || "-h" == s_argument)) {
            print_help();
            return EXIT_OK;
        }
    }
    std::string s_command;
    std::vector<std::string> o_rest;
    for (const std::string &s_argument : o_arguments) {
        if (s_command.empty() && !s_argument.empty() && '-' != s_argument[0]) {
            s_command = s_argument;
        } else if (!s_command.empty()) {
            o_rest.push_back(s_argument);
        } else if (util::starts_with(s_argument, "-") && "--" != s_argument &&
                   "--json" != s_argument) {
            std::cerr << "filetype: unknown option " << s_argument << "\n";
            return EXIT_USAGE;
        }
    }
    if (s_command.empty()) {
        print_usage_error();
        return EXIT_USAGE;
    }
    if ("catalog-enrich" != s_command &&
        (parse_flag(o_rest, "--help") || parse_flag(o_rest, "-h"))) {
        print_help();
        return EXIT_OK;
    }
    // Global --json applies to every subcommand.
    bool b_global_json = false;
    for (const std::string &s_argument : o_arguments) {
        if (s_argument == s_command) {
            break;
        }
        if ("--json" == s_argument) {
            b_global_json = true;
        }
    }
    if (b_global_json && !parse_flag(o_rest, "--json")) {
        o_rest.insert(o_rest.begin(), "--json");
    }
    try {
        // The enrich alias accepts the catalog-enrich options, not the catalog ones.
        if ("catalog" != s_command && 0 < COMMAND_OPTIONS.count(s_command) &&
            !options_are_known(s_command, o_rest)) {
            return EXIT_USAGE;
        }
        if ("identify" == s_command) {
            return command_identify(o_rest);
        }
        if ("apps" == s_command) {
            return command_apps(o_rest);
        }
        if ("open" == s_command) {
            return command_open(o_rest);
        }
        if ("choose" == s_command) {
            return command_choose(o_rest);
        }
        if ("handle" == s_command) {
            return command_handle(o_rest);
        }
        if ("scan" == s_command) {
            return command_scan(o_rest);
        }
        if ("handler" == s_command) {
            return command_handler(o_rest);
        }
        if ("inspect" == s_command) {
            return command_inspect(o_rest);
        }
        if ("capabilities" == s_command) {
            return command_capabilities(o_rest);
        }
        if ("catalog" == s_command) {
            const command_options_o &o_enrich_options = COMMAND_OPTIONS.at("catalog-enrich");
            std::size_t u_enrich = std::string::npos;
            for (std::size_t u_index = 0; u_index < o_rest.size(); ++u_index) {
                const std::string &s_argument = o_rest[u_index];
                if ("--" == s_argument) {
                    break;
                }
                if (util::starts_with(s_argument, "--")) {
                    if (std::string::npos == s_argument.find('=') &&
                        0 < o_enrich_options.o_values.count(s_argument)) {
                        ++u_index;
                    }
                    continue;
                }
                if ("enrich" == s_argument) {
                    u_enrich = u_index;
                }
                break;
            }
            if (std::string::npos != u_enrich) {
                std::vector<std::string> o_enrich_arguments;
                o_enrich_arguments.reserve(o_rest.size() - 1);
                for (std::size_t u_index = 0; u_index < o_rest.size(); ++u_index) {
                    if (u_index != u_enrich) {
                        o_enrich_arguments.push_back(o_rest[u_index]);
                    }
                }
                return options_are_known("catalog-enrich", o_enrich_arguments)
                           ? command_catalog_enrich(o_enrich_arguments)
                           : EXIT_USAGE;
            }
            return options_are_known("catalog", o_rest) ? command_catalog(o_rest) : EXIT_USAGE;
        }
        if ("about-history" == s_command) {
            return command_about_history(o_rest);
        }
        if ("types" == s_command) {
            return command_types(o_rest);
        }
        if ("catalog-export" == s_command) {
            return command_catalog_export(o_rest);
        }
        if ("catalog-enrich" == s_command) {
            return command_catalog_enrich(o_rest);
        }
        if ("doctor" == s_command) {
            return command_doctor(o_rest);
        }
        if ("version" == s_command) {
            if (parse_flag(o_rest, "--json")) {
                json::value_c o_document = json::value_c::make_object();
                o_document.set_member("program", json::value_c::make_string("filetype"));
                o_document.set_member("version",
                                      json::value_c::make_string(version::version_string()));
                o_document.set_member("build_counter",
                                      json::value_c::make_int(version::version_build_counter()));
                o_document.set_member(
                    "line", json::value_c::make_string(version::version_line("filetype")));
                print_json_document(o_document);
            } else {
                std::cout << version::version_line("filetype") << "\n";
            }
            return EXIT_OK;
        }
        std::cerr << "filetype: unknown command " << s_command << "\n";
        return EXIT_USAGE;
    } catch (const catalog::catalog_error_c &o_error) {
        std::cerr << "filetype: " << o_error.what() << "\n";
        return EXIT_FAILURE;
    } catch (const std::exception &o_error) {
        std::cerr << "filetype: " << o_error.what() << "\n";
        return EXIT_FAILURE;
    }
}

}  // namespace filetype::tools
