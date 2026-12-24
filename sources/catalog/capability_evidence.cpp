#include "catalog/capability_evidence.h"

#include "catalog/application_catalog.h"
#include "catalog/capability_actions.h"
#include "mime/mime_index.h"
#include "util/text.h"

#include <cctype>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>
#include <string>

namespace filetype::catalog {

namespace {

const std::set<std::string> CLASSIFICATIONS = {"tested",  "documented", "advertised",
                                               "curated", "inferred",   "unknown"};
const std::set<std::string> OUTCOMES = {"passed",      "partial",  "failed",
                                        "unavailable", "untested", "inconclusive"};
const std::set<std::string> REVIEW_STATUSES = {"reviewed", "pending", "disputed", "superseded"};

std::string require_string(const json::value_c &o_raw, const std::string &s_key,
                           const std::string &s_label) {
    const json::value_c *p_value = o_raw.member(s_key);
    if (nullptr == p_value || !p_value->is_string() || util::trim(p_value->as_string()).empty()) {
        throw catalog_error_c(s_label + ": " + s_key + " must be a non-empty string");
    }
    return util::trim(p_value->as_string());
}

std::string optional_string(const json::value_c &o_raw, const std::string &s_key,
                            const std::string &s_label) {
    const json::value_c *p_value = o_raw.member(s_key);
    if (nullptr == p_value) {
        return "";
    }
    if (!p_value->is_string() || util::trim(p_value->as_string()).empty()) {
        throw catalog_error_c(s_label + ": " + s_key + " must be a non-empty string when present");
    }
    return util::trim(p_value->as_string());
}

std::vector<std::string> require_string_array(const json::value_c &o_raw, const std::string &s_key,
                                              const std::string &s_label, bool b_allow_empty) {
    const json::value_c *p_value = o_raw.member(s_key);
    if (nullptr == p_value || !p_value->is_array()) {
        throw catalog_error_c(s_label + ": " + s_key + " must be a list of strings");
    }
    std::vector<std::string> o_values;
    for (const json::value_c &o_item : p_value->items()) {
        if (!o_item.is_string() || util::trim(o_item.as_string()).empty()) {
            throw catalog_error_c(s_label + ": " + s_key + " must be a list of non-empty strings");
        }
        o_values.push_back(util::trim(o_item.as_string()));
    }
    if (o_values.empty() && !b_allow_empty) {
        throw catalog_error_c(s_label + ": " + s_key + " must not be empty");
    }
    return o_values;
}

std::vector<std::string> require_diagnostics(const json::value_c &o_raw,
                                             const std::string &s_label) {
    const json::value_c *p_value = o_raw.member("diagnostics");
    if (nullptr == p_value || !p_value->is_array()) {
        throw catalog_error_c(s_label + ": diagnostics must be a list of strings");
    }
    std::vector<std::string> o_values;
    for (const json::value_c &o_item : p_value->items()) {
        if (!o_item.is_string() || util::trim(o_item.as_string()).empty()) {
            throw catalog_error_c(s_label + ": diagnostics must be a list of non-empty strings");
        }
        o_values.push_back(util::trim(o_item.as_string()));
    }
    return o_values;
}

bool is_iso_date(const std::string &s_value) {
    if (10 != s_value.size() || '-' != s_value[4] || '-' != s_value[7]) {
        return false;
    }
    for (std::size_t u_index = 0; u_index < s_value.size(); ++u_index) {
        if (4 == u_index || 7 == u_index) {
            continue;
        }
        if (0 == std::isdigit(static_cast<unsigned char>(s_value[u_index]))) {
            return false;
        }
    }
    const int i_year = std::stoi(s_value.substr(0, 4));
    const int i_month = std::stoi(s_value.substr(5, 2));
    const int i_day = std::stoi(s_value.substr(8, 2));
    if (1 > i_month || 12 < i_month || 1 > i_day) {
        return false;
    }
    static const int MONTH_DAYS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int i_limit = MONTH_DAYS[i_month - 1];
    if (2 == i_month && ((0 == i_year % 4 && 0 != i_year % 100) || 0 == i_year % 400)) {
        i_limit = 29;
    }
    return i_day <= i_limit;
}

void require_iso_date(const json::value_c &o_raw, const std::string &s_key,
                      const std::string &s_label) {
    const std::string s_value = require_string(o_raw, s_key, s_label);
    if (!is_iso_date(s_value)) {
        throw catalog_error_c(s_label + ": " + s_key + " must be a YYYY-MM-DD date");
    }
}

const json::value_c *require_object(const json::value_c &o_raw, const std::string &s_key,
                                    const std::string &s_label) {
    const json::value_c *p_value = o_raw.member(s_key);
    if (nullptr == p_value || !p_value->is_object()) {
        throw catalog_error_c(s_label + ": " + s_key + " must be an object");
    }
    return p_value;
}

capability_claim_o parse_claim(const json::value_c &o_raw, const std::string &s_label) {
    const json::value_c &o_claim = *require_object(o_raw, "claim", s_label);
    capability_claim_o o_result;
    o_result.s_application = require_string(o_claim, "application", s_label + ".claim");
    o_result.s_mime = require_string(o_claim, "mime", s_label + ".claim");
    o_result.s_action = require_string(o_claim, "action", s_label + ".claim");
    if (!mime::is_valid_mime(o_result.s_mime) || std::string::npos != o_result.s_mime.find('*')) {
        throw catalog_error_c(s_label + ".claim: mime must be an exact MIME type");
    }
    return o_result;
}

capability_documentation_o parse_documentation(const json::value_c &o_raw,
                                               const std::string &s_label) {
    const json::value_c &o_documentation = *require_object(o_raw, "documentation", s_label);
    const std::string s_documentation = s_label + ".documentation";
    capability_documentation_o o_result;
    o_result.s_publisher = require_string(o_documentation, "publisher", s_documentation);
    o_result.s_title = require_string(o_documentation, "title", s_documentation);
    o_result.s_url = optional_string(o_documentation, "url", s_documentation);
    o_result.s_reference = optional_string(o_documentation, "reference", s_documentation);
    o_result.s_section = require_string(o_documentation, "section", s_documentation);
    o_result.s_source_version = optional_string(o_documentation, "source_version", s_documentation);
    if (o_result.s_url.empty() && o_result.s_reference.empty()) {
        throw catalog_error_c(s_documentation + ": url or reference must be present");
    }
    if (!o_result.s_url.empty() && !is_http_url(o_result.s_url)) {
        throw catalog_error_c(s_documentation + ": url must be an HTTP(S) URL");
    }
    return o_result;
}

capability_verification_o parse_verification(const json::value_c &o_raw,
                                             const std::string &s_label) {
    const json::value_c &o_verification = *require_object(o_raw, "verification", s_label);
    const std::string s_verification = s_label + ".verification";
    capability_verification_o o_result;
    o_result.s_procedure = require_string(o_verification, "procedure", s_verification);
    o_result.s_fixture = require_string(o_verification, "fixture", s_verification);
    o_result.s_software_version =
        require_string(o_verification, "software_version", s_verification);
    o_result.s_environment = require_string(o_verification, "environment", s_verification);
    require_iso_date(o_verification, "date", s_verification);
    o_result.s_date = require_string(o_verification, "date", s_verification);
    o_result.s_expected = require_string(o_verification, "expected", s_verification);
    o_result.s_observation = require_string(o_verification, "observation", s_verification);
    o_result.s_outcome = require_string(o_verification, "outcome", s_verification);
    if (!is_capability_outcome(o_result.s_outcome)) {
        throw catalog_error_c(s_verification + ": unknown outcome " + o_result.s_outcome);
    }
    o_result.o_diagnostics = require_diagnostics(o_verification, s_verification);
    return o_result;
}

capability_review_o parse_review(const json::value_c &o_raw, const std::string &s_label) {
    const json::value_c &o_review = *require_object(o_raw, "review", s_label);
    const std::string s_review = s_label + ".review";
    capability_review_o o_result;
    o_result.s_status = require_string(o_review, "status", s_review);
    if (0 == REVIEW_STATUSES.count(o_result.s_status)) {
        throw catalog_error_c(s_review + ": unknown review status " + o_result.s_status);
    }
    require_iso_date(o_review, "date", s_review);
    o_result.s_date = require_string(o_review, "date", s_review);
    o_result.o_unresolved_discrepancies =
        require_string_array(o_review, "unresolved_discrepancies", s_review, true);
    o_result.o_supersedes = require_string_array(o_review, "supersedes", s_review, true);
    return o_result;
}

} // namespace

bool is_capability_classification(const std::string &s_value) {
    return 0 < CLASSIFICATIONS.count(s_value);
}

bool is_capability_outcome(const std::string &s_value) {
    return 0 < OUTCOMES.count(s_value);
}

json::value_c capability_claim_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("application", json::value_c::make_string(s_application));
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("action", json::value_c::make_string(s_action));
    return o_value;
}

json::value_c capability_documentation_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("publisher", json::value_c::make_string(s_publisher));
    o_value.set_member("title", json::value_c::make_string(s_title));
    o_value.set_member("url", json::value_c::make_string(s_url));
    o_value.set_member("reference", json::value_c::make_string(s_reference));
    o_value.set_member("section", json::value_c::make_string(s_section));
    o_value.set_member("source_version", json::value_c::make_string(s_source_version));
    return o_value;
}

json::value_c capability_verification_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("procedure", json::value_c::make_string(s_procedure));
    o_value.set_member("fixture", json::value_c::make_string(s_fixture));
    o_value.set_member("software_version", json::value_c::make_string(s_software_version));
    o_value.set_member("environment", json::value_c::make_string(s_environment));
    o_value.set_member("date", json::value_c::make_string(s_date));
    o_value.set_member("expected", json::value_c::make_string(s_expected));
    o_value.set_member("observation", json::value_c::make_string(s_observation));
    o_value.set_member("outcome", json::value_c::make_string(s_outcome));
    auto o_diagnostics_value = json::value_c::make_array();
    for (const std::string &s_diagnostic : o_diagnostics) {
        o_diagnostics_value.append_item(json::value_c::make_string(s_diagnostic));
    }
    o_value.set_member("diagnostics", o_diagnostics_value);
    return o_value;
}

json::value_c capability_review_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("status", json::value_c::make_string(s_status));
    o_value.set_member("date", json::value_c::make_string(s_date));
    auto o_discrepancies = json::value_c::make_array();
    for (const std::string &s_discrepancy : o_unresolved_discrepancies) {
        o_discrepancies.append_item(json::value_c::make_string(s_discrepancy));
    }
    o_value.set_member("unresolved_discrepancies", o_discrepancies);
    auto o_supersedes_value = json::value_c::make_array();
    for (const std::string &s_id : o_supersedes) {
        o_supersedes_value.append_item(json::value_c::make_string(s_id));
    }
    o_value.set_member("supersedes", o_supersedes_value);
    return o_value;
}

json::value_c capability_evidence_record_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("id", json::value_c::make_string(s_id));
    o_value.set_member("claim", o_claim.to_json());
    o_value.set_member("classification", json::value_c::make_string(s_classification));
    o_value.set_member("summary", json::value_c::make_string(s_summary));
    auto o_versions_value = json::value_c::make_array();
    for (const std::string &s_version : o_versions) {
        o_versions_value.append_item(json::value_c::make_string(s_version));
    }
    o_value.set_member("versions", o_versions_value);
    auto o_conditions_value = json::value_c::make_array();
    for (const std::string &s_condition : o_conditions) {
        o_conditions_value.append_item(json::value_c::make_string(s_condition));
    }
    o_value.set_member("conditions", o_conditions_value);
    auto o_dependencies_value = json::value_c::make_array();
    for (const std::string &s_dependency : o_dependencies) {
        o_dependencies_value.append_item(json::value_c::make_string(s_dependency));
    }
    o_value.set_member("dependencies", o_dependencies_value);
    auto o_limitations_value = json::value_c::make_array();
    for (const std::string &s_limitation : o_limitations) {
        o_limitations_value.append_item(json::value_c::make_string(s_limitation));
    }
    o_value.set_member("limitations", o_limitations_value);
    if (o_documentation) {
        o_value.set_member("documentation", o_documentation->to_json());
    }
    if (o_verification) {
        o_value.set_member("verification", o_verification->to_json());
    }
    o_value.set_member("review", o_review.to_json());
    return o_value;
}

capability_evidence_c capability_evidence_c::load(const std::string &s_path) {
    std::string s_evidence_path = s_path;
    if (s_evidence_path.empty()) {
        const char *s_override = std::getenv("FILETYPE_CAPABILITY_EVIDENCE_FILE");
        if (nullptr != s_override && '\0' != s_override[0]) {
            s_evidence_path = s_override;
        }
    }
    std::string s_text;
    std::string s_display_path;
    bool b_ok = false;
    if (!s_evidence_path.empty()) {
        s_display_path = s_evidence_path;
        s_text = util::read_text_file(s_evidence_path, b_ok);
        if (!b_ok) {
            throw catalog_error_c("cannot read capability evidence " + s_evidence_path);
        }
    } else {
        s_display_path = "embedded:capability-evidence.json";
        s_text = embedded_capability_evidence_json();
    }
    json::value_c o_raw;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_raw, s_error)) {
        throw catalog_error_c("capability evidence " + s_display_path +
                              " is not valid JSON: " + s_error);
    }
    return from_document(o_raw, s_display_path);
}

capability_evidence_c capability_evidence_c::from_document(const json::value_c &o_raw,
                                                           const std::string &s_path) {
    if (!o_raw.is_object()) {
        throw catalog_error_c("the capability evidence root must be an object");
    }
    const json::value_c *p_schema = o_raw.member("schema");
    if (nullptr == p_schema || !p_schema->is_number() ||
        CAPABILITY_EVIDENCE_SCHEMA != static_cast<int>(p_schema->as_number())) {
        throw catalog_error_c("unsupported capability evidence schema");
    }
    if (nullptr != o_raw.member("updated")) {
        require_iso_date(o_raw, "updated", "capability evidence");
    }
    const json::value_c *p_records = o_raw.member("records");
    if (nullptr == p_records || !p_records->is_array()) {
        throw catalog_error_c("the capability evidence has no records list");
    }
    capability_evidence_c o_evidence;
    o_evidence.s_path = s_path;
    o_evidence.i_schema = CAPABILITY_EVIDENCE_SCHEMA;
    std::set<std::string> o_seen_ids;
    int i_index = 0;
    for (const json::value_c &o_item : p_records->items()) {
        std::string s_label = "records[" + std::to_string(i_index) + "]";
        ++i_index;
        if (!o_item.is_object()) {
            throw catalog_error_c(s_label + " must be an object");
        }
        capability_evidence_record_o o_record;
        o_record.s_id = require_string(o_item, "id", s_label);
        s_label = "evidence " + o_record.s_id;
        if (!o_seen_ids.insert(o_record.s_id).second) {
            throw catalog_error_c("duplicate evidence record id: " + o_record.s_id);
        }
        o_record.o_claim = parse_claim(o_item, s_label);
        o_record.s_classification = require_string(o_item, "classification", s_label);
        if (!is_capability_classification(o_record.s_classification)) {
            throw catalog_error_c(s_label + ": unknown classification " +
                                  o_record.s_classification);
        }
        o_record.s_summary = require_string(o_item, "summary", s_label);
        o_record.o_versions = require_string_array(o_item, "versions", s_label, false);
        o_record.o_conditions = require_string_array(o_item, "conditions", s_label, true);
        o_record.o_dependencies = require_string_array(o_item, "dependencies", s_label, true);
        o_record.o_limitations = require_string_array(o_item, "limitations", s_label, true);
        if (nullptr != o_item.member("documentation") ||
            "documented" == o_record.s_classification ||
            "advertised" == o_record.s_classification) {
            o_record.o_documentation = parse_documentation(o_item, s_label);
        }
        if (nullptr != o_item.member("verification") || "tested" == o_record.s_classification) {
            o_record.o_verification = parse_verification(o_item, s_label);
        }
        o_record.o_review = parse_review(o_item, s_label);
        o_evidence.records.push_back(o_record);
    }
    for (const auto &o_record : o_evidence.records) {
        for (const std::string &s_id : o_record.o_review.o_supersedes) {
            if (s_id == o_record.s_id) {
                throw catalog_error_c("evidence " + o_record.s_id +
                                      ": supersedes must not name itself");
            }
            if (0 == o_seen_ids.count(s_id)) {
                throw catalog_error_c("evidence " + o_record.s_id + ": supersedes unknown record " +
                                      s_id);
            }
        }
    }
    return o_evidence;
}

bool capability_evidence_c::has_applicable_pass(const capability_claim_o &o_claim) const {
    for (const auto &o_record : records) {
        if (o_record.o_claim.s_application != o_claim.s_application ||
            o_record.o_claim.s_mime != o_claim.s_mime ||
            o_record.o_claim.s_action != o_claim.s_action) {
            continue;
        }
        if ("tested" == o_record.s_classification && "reviewed" == o_record.o_review.s_status &&
            o_record.o_verification && "passed" == o_record.o_verification->s_outcome) {
            return true;
        }
    }
    return false;
}

std::vector<std::string>
capability_evidence_c::validate(const application_catalog_c &o_catalog) const {
    std::vector<std::string> o_errors;
    for (const auto &o_record : records) {
        const auto p_application = o_catalog.get(o_record.o_claim.s_application);
        if (!p_application) {
            o_errors.push_back(o_record.s_id + ": orphaned claim: unknown application " +
                               o_record.o_claim.s_application);
            continue;
        }
        bool b_found = false;
        for (const auto &o_capability : p_application->o_capabilities) {
            if (o_capability.s_mime == o_record.o_claim.s_mime &&
                o_capability.s_action == o_record.o_claim.s_action) {
                b_found = true;
                break;
            }
        }
        if (!b_found) {
            o_errors.push_back(
                o_record.s_id + ": orphaned claim: " + o_record.o_claim.s_application + " has no " +
                o_record.o_claim.s_mime + " " + o_record.o_claim.s_action + " capability");
        }
    }
    for (const auto &p_application : o_catalog.applications) {
        for (std::size_t u_index = 0; u_index < p_application->o_capabilities.size(); ++u_index) {
            const auto &o_capability = p_application->o_capabilities[u_index];
            const std::string s_label =
                p_application->s_id + ".capabilities[" + std::to_string(u_index) + "]";
            if (!is_capability_classification(o_capability.s_evidence)) {
                o_errors.push_back(s_label + ": unknown evidence classification " +
                                   o_capability.s_evidence);
                continue;
            }
            if ("curated" == o_capability.s_evidence) {
                continue;
            }
            bool b_supported = false;
            for (const auto &o_record : records) {
                if (o_record.o_claim.s_application != p_application->s_id ||
                    o_record.o_claim.s_mime != o_capability.s_mime ||
                    o_record.o_claim.s_action != o_capability.s_action ||
                    o_record.s_classification != o_capability.s_evidence ||
                    "reviewed" != o_record.o_review.s_status) {
                    continue;
                }
                if ("tested" == o_capability.s_evidence &&
                    (!o_record.o_verification || "passed" != o_record.o_verification->s_outcome)) {
                    continue;
                }
                b_supported = true;
                break;
            }
            if (!b_supported) {
                std::string s_message =
                    s_label + ": evidence \"" + o_capability.s_evidence + "\" requires a reviewed ";
                s_message += ("tested" == o_capability.s_evidence)
                                 ? "passing test record"
                                 : o_capability.s_evidence + " evidence record";
                o_errors.push_back(s_message);
            }
        }
    }
    return o_errors;
}

namespace {

std::string today_date() {
    const std::time_t o_now = std::time(nullptr);
    struct tm o_local;
    ::localtime_r(&o_now, &o_local);
    char s_buffer[16];
    std::strftime(s_buffer, sizeof(s_buffer), "%Y-%m-%d", &o_local);
    return s_buffer;
}

int days_between(const std::string &s_earlier, const std::string &s_later) {
    struct tm o_earlier = {};
    struct tm o_later = {};
    o_earlier.tm_year = std::stoi(s_earlier.substr(0, 4)) - 1900;
    o_earlier.tm_mon = std::stoi(s_earlier.substr(5, 2)) - 1;
    o_earlier.tm_mday = std::stoi(s_earlier.substr(8, 2));
    o_later.tm_year = std::stoi(s_later.substr(0, 4)) - 1900;
    o_later.tm_mon = std::stoi(s_later.substr(5, 2)) - 1;
    o_later.tm_mday = std::stoi(s_later.substr(8, 2));
    const std::time_t t_earlier = std::mktime(&o_earlier);
    const std::time_t t_later = std::mktime(&o_later);
    if (-1 == t_earlier || -1 == t_later) {
        return 0;
    }
    return static_cast<int>((t_later - t_earlier) / (60 * 60 * 24));
}

bool has_reference(const capability_evidence_record_o &o_record) {
    return o_record.o_documentation &&
           (!o_record.o_documentation->s_url.empty() ||
            !o_record.o_documentation->s_reference.empty());
}

json::value_c string_array(const std::vector<std::string> &o_values) {
    auto o_array = json::value_c::make_array();
    for (const std::string &s_value : o_values) {
        o_array.append_item(json::value_c::make_string(s_value));
    }
    return o_array;
}

json::value_c record_summary(const capability_evidence_record_o &o_record) {
    auto o_value = json::value_c::make_object();
    o_value.set_member("id", json::value_c::make_string(o_record.s_id));
    o_value.set_member("classification", json::value_c::make_string(o_record.s_classification));
    o_value.set_member("summary", json::value_c::make_string(o_record.s_summary));
    o_value.set_member("versions", string_array(o_record.o_versions));
    o_value.set_member("conditions", string_array(o_record.o_conditions));
    o_value.set_member("dependencies", string_array(o_record.o_dependencies));
    o_value.set_member("limitations", string_array(o_record.o_limitations));
    o_value.set_member("review_status", json::value_c::make_string(o_record.o_review.s_status));
    o_value.set_member("review_date", json::value_c::make_string(o_record.o_review.s_date));
    o_value.set_member("unresolved_discrepancies",
                       string_array(o_record.o_review.o_unresolved_discrepancies));
    if (o_record.o_documentation) {
        o_value.set_member("documentation", o_record.o_documentation->to_json());
    }
    if (o_record.o_verification) {
        o_value.set_member("verification", o_record.o_verification->to_json());
    }
    return o_value;
}

}  // namespace

json::value_c capability_evidence_c::evidence_report(
    const application_catalog_c &o_catalog, const capability_actions_c &o_actions,
    const std::string &s_application, const std::string &s_mime, const std::string &s_action,
    const std::string &s_as_of) const {
    const std::string s_date = s_as_of.empty() ? today_date() : s_as_of;
    auto o_document = json::value_c::make_object();
    auto o_claims = json::value_c::make_array();
    for (const auto &p_application : o_catalog.applications) {
        if (!s_application.empty() && p_application->s_id != s_application) {
            continue;
        }
        for (const auto &o_capability : p_application->o_capabilities) {
            if (!s_mime.empty() && o_capability.s_mime != s_mime) {
                continue;
            }
            if (!s_action.empty() && o_capability.s_action != s_action) {
                continue;
            }
            auto o_claim = json::value_c::make_object();
            o_claim.set_member("application", json::value_c::make_string(p_application->s_id));
            o_claim.set_member("application_name", json::value_c::make_string(p_application->s_name));
            o_claim.set_member("mime", json::value_c::make_string(o_capability.s_mime));
            o_claim.set_member("action", json::value_c::make_string(o_capability.s_action));
            const capability_action_o *p_action = o_actions.get(o_capability.s_action);
            o_claim.set_member("label", json::value_c::make_string(
                                            p_action ? p_action->s_label : o_capability.label()));
            o_claim.set_member("support", json::value_c::make_string(o_capability.s_support));
            o_claim.set_member("evidence", json::value_c::make_string(o_capability.s_evidence));
            o_claim.set_member("detail", json::value_c::make_string(o_capability.s_detail));
            auto o_records = json::value_c::make_array();
            std::set<std::string> o_classifications;
            std::vector<std::string> o_limitations;
            std::vector<std::string> o_unresolved;
            std::vector<std::string> o_missing_references;
            std::vector<std::string> o_version_mismatches;
            bool b_conflict = false;
            bool b_passed = false;
            bool b_non_pass = false;
            bool b_outdated = false;
            for (const auto &o_record : records) {
                if (o_record.o_claim.s_application != p_application->s_id ||
                    o_record.o_claim.s_mime != o_capability.s_mime ||
                    o_record.o_claim.s_action != o_capability.s_action) {
                    continue;
                }
                o_records.append_item(record_summary(o_record));
                o_classifications.insert(o_record.s_classification);
                for (const std::string &s_limitation : o_record.o_limitations) {
                    o_limitations.push_back(s_limitation);
                }
                for (const std::string &s_item : o_record.o_review.o_unresolved_discrepancies) {
                    o_unresolved.push_back(s_item);
                }
                if (("documented" == o_record.s_classification ||
                     "advertised" == o_record.s_classification) &&
                    !has_reference(o_record)) {
                    o_missing_references.push_back(o_record.s_id);
                }
                if (o_record.o_verification) {
                    if ("passed" == o_record.o_verification->s_outcome) {
                        b_passed = true;
                    } else {
                        b_non_pass = true;
                    }
                    if (!o_record.o_verification->s_date.empty() &&
                        365 < days_between(o_record.o_verification->s_date, s_date)) {
                        b_outdated = true;
                    }
                }
                if (180 < days_between(o_record.o_review.s_date, s_date)) {
                    b_outdated = true;
                }
                if (o_record.o_documentation && !o_record.o_documentation->s_source_version.empty()) {
                    bool b_match = false;
                    for (const std::string &s_version : o_record.o_versions) {
                        if ("all" == s_version ||
                            s_version == o_record.o_documentation->s_source_version) {
                            b_match = true;
                            break;
                        }
                    }
                    if (!b_match) {
                        o_version_mismatches.push_back(o_record.s_id);
                    }
                }
            }
            b_conflict = b_passed && b_non_pass;
            o_claim.set_member("records", o_records);
            o_claim.set_member("record_count", json::value_c::make_int(o_records.items().size()));
            o_claim.set_member("classifications", string_array(
                                                      std::vector<std::string>(o_classifications.begin(),
                                                                               o_classifications.end())));
            o_claim.set_member("has_tested_pass", json::value_c::make_boolean(b_passed));
            o_claim.set_member("conflict", json::value_c::make_boolean(b_conflict));
            o_claim.set_member("outdated", json::value_c::make_boolean(b_outdated));
            o_claim.set_member("missing_references", string_array(o_missing_references));
            o_claim.set_member("version_mismatches", string_array(o_version_mismatches));
            o_claim.set_member("limitations", string_array(o_limitations));
            o_claim.set_member("unresolved_questions", string_array(o_unresolved));
            o_claims.append_item(o_claim);
        }
    }
    o_document.set_member("as_of", json::value_c::make_string(s_date));
    o_document.set_member("evidence_path", json::value_c::make_string(s_path));
    o_document.set_member("claims", o_claims);
    return o_document;
}

json::value_c capability_evidence_c::coverage_report(
    const application_catalog_c &o_catalog, const capability_actions_c &o_actions,
    const std::string &s_mime, const std::string &s_as_of, int i_review_days) const {
    const std::string s_date = s_as_of.empty() ? today_date() : s_as_of;
    auto o_document = json::value_c::make_object();
    std::set<std::string> o_claims_seen;
    int i_claims = 0;
    int i_with_documented = 0;
    int i_with_tested = 0;
    int i_curated_only = 0;
    std::set<std::string> o_missing_evidence;
    std::set<std::string> o_conflicting_claims;
    std::set<std::string> o_outdated_claims;
    std::set<std::string> o_missing_references;
    std::set<std::string> o_version_mismatches;
    auto o_actions_value = json::value_c::make_array();
    std::map<std::string, int> o_action_counts;
    std::map<std::string, int> o_action_documented;
    for (const auto &p_application : o_catalog.applications) {
        for (const auto &o_capability : p_application->o_capabilities) {
            if (!s_mime.empty() && o_capability.s_mime != s_mime) {
                continue;
            }
            const std::string s_key = p_application->s_id + "|" + o_capability.s_mime + "|" +
                                      o_capability.s_action;
            if (!o_claims_seen.insert(s_key).second) {
                continue;
            }
            ++i_claims;
            ++o_action_counts[o_capability.s_action];
            bool b_doc = false;
            bool b_test = false;
            bool b_passed = false;
            bool b_nonpass = false;
            bool b_old = false;
            bool b_ref_missing = false;
            bool b_version_bad = false;
            for (const auto &o_record : records) {
                if (o_record.o_claim.s_application != p_application->s_id ||
                    o_record.o_claim.s_mime != o_capability.s_mime ||
                    o_record.o_claim.s_action != o_capability.s_action) {
                    continue;
                }
                if ("documented" == o_record.s_classification) {
                    b_doc = true;
                    if (has_reference(o_record)) {
                        ++o_action_documented[o_capability.s_action];
                    } else {
                        b_ref_missing = true;
                    }
                }
                if ("tested" == o_record.s_classification) {
                    b_test = true;
                    if (o_record.o_verification &&
                        "passed" == o_record.o_verification->s_outcome) {
                        b_passed = true;
                    } else {
                        b_nonpass = true;
                    }
                }
                if (("documented" == o_record.s_classification ||
                     "advertised" == o_record.s_classification) &&
                    !has_reference(o_record)) {
                    b_ref_missing = true;
                }
                if (i_review_days < days_between(o_record.o_review.s_date, s_date)) {
                    b_old = true;
                }
                if (o_record.o_documentation &&
                    !o_record.o_documentation->s_source_version.empty()) {
                    bool b_match = false;
                    for (const std::string &s_version : o_record.o_versions) {
                        if ("all" == s_version ||
                            s_version == o_record.o_documentation->s_source_version) {
                            b_match = true;
                            break;
                        }
                    }
                    if (!b_match) {
                        b_version_bad = true;
                    }
                }
            }
            if (b_doc) {
                ++i_with_documented;
            }
            if (b_test && b_passed) {
                ++i_with_tested;
            }
            if (!b_doc && !b_test) {
                ++i_curated_only;
                o_missing_evidence.insert(s_key);
            }
            if (b_passed && b_nonpass) {
                o_conflicting_claims.insert(s_key);
            }
            if (b_old) {
                o_outdated_claims.insert(s_key);
            }
            if (b_ref_missing) {
                o_missing_references.insert(s_key);
            }
            if (b_version_bad) {
                o_version_mismatches.insert(s_key);
            }
        }
    }
    std::set<std::string> o_all_actions;
    for (const auto &o_action : o_actions.actions) {
        o_all_actions.insert(o_action.s_id);
    }
    for (const std::string &s_action : o_all_actions) {
        if (0 == o_action_counts.count(s_action)) {
            continue;
        }
        auto o_entry = json::value_c::make_object();
        o_entry.set_member("action", json::value_c::make_string(s_action));
        const capability_action_o *p_action = o_actions.get(s_action);
        o_entry.set_member("label", json::value_c::make_string(p_action ? p_action->s_label : ""));
        o_entry.set_member("claims", json::value_c::make_int(o_action_counts[s_action]));
        o_entry.set_member("documented",
                           json::value_c::make_int(o_action_documented[s_action]));
        o_actions_value.append_item(o_entry);
    }
    auto o_to_array = [](const std::set<std::string> &o_set) {
        auto o_array = json::value_c::make_array();
        for (const std::string &s_item : o_set) {
            o_array.append_item(json::value_c::make_string(s_item));
        }
        return o_array;
    };
    o_document.set_member("as_of", json::value_c::make_string(s_date));
    o_document.set_member("mime", json::value_c::make_string(s_mime));
    o_document.set_member("review_days", json::value_c::make_int(i_review_days));
    o_document.set_member("claims", json::value_c::make_int(i_claims));
    o_document.set_member("distinct_claims", json::value_c::make_int(i_claims));
    o_document.set_member("records", json::value_c::make_int(records.size()));
    o_document.set_member("claims_with_documented_evidence", json::value_c::make_int(i_with_documented));
    o_document.set_member("claims_with_tested_evidence", json::value_c::make_int(i_with_tested));
    o_document.set_member("curated_only_claims", json::value_c::make_int(i_curated_only));
    o_document.set_member("missing_evidence", o_to_array(o_missing_evidence));
    o_document.set_member("conflicting_claims", o_to_array(o_conflicting_claims));
    o_document.set_member("outdated_claims", o_to_array(o_outdated_claims));
    o_document.set_member("missing_references", o_to_array(o_missing_references));
    o_document.set_member("version_mismatches", o_to_array(o_version_mismatches));
    o_document.set_member("actions", o_actions_value);
    return o_document;
}

json::value_c capability_evidence_c::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("schema", json::value_c::make_int(i_schema));
    o_value.set_member("path", json::value_c::make_string(s_path));
    auto o_records = json::value_c::make_array();
    for (const auto &o_record : records) {
        o_records.append_item(o_record.to_json());
    }
    o_value.set_member("records", o_records);
    return o_value;
}

} // namespace filetype::catalog
