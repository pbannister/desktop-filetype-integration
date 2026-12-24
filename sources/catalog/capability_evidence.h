#pragma once

#include "util/json.h"

#include <optional>
#include <string>
#include <vector>

namespace filetype::catalog {

constexpr int CAPABILITY_EVIDENCE_SCHEMA = 1;

class application_catalog_c;
class capability_actions_c;

bool is_capability_classification(const std::string &s_value);
bool is_capability_outcome(const std::string &s_value);

struct capability_claim_o {
    std::string s_application;
    std::string s_mime;
    std::string s_action;

    json::value_c to_json() const;
};

struct capability_documentation_o {
    std::string s_publisher;
    std::string s_title;
    std::string s_url;
    std::string s_reference;
    std::string s_section;
    std::string s_source_version;

    json::value_c to_json() const;
};

struct capability_verification_o {
    std::string s_procedure;
    std::string s_fixture;
    std::string s_software_version;
    std::string s_environment;
    std::string s_date;
    std::string s_expected;
    std::string s_observation;
    std::string s_outcome;
    std::vector<std::string> o_diagnostics;

    json::value_c to_json() const;
};

struct capability_review_o {
    std::string s_status;
    std::string s_date;
    std::vector<std::string> o_unresolved_discrepancies;
    std::vector<std::string> o_supersedes;

    json::value_c to_json() const;
};

struct capability_evidence_record_o {
    std::string s_id;
    capability_claim_o o_claim;
    std::string s_classification;
    std::string s_summary;
    std::vector<std::string> o_versions;
    std::vector<std::string> o_conditions;
    std::vector<std::string> o_dependencies;
    std::vector<std::string> o_limitations;
    std::optional<capability_documentation_o> o_documentation;
    std::optional<capability_verification_o> o_verification;
    capability_review_o o_review;

    json::value_c to_json() const;
};

class capability_evidence_c {
  public:
    static capability_evidence_c load(const std::string &s_path = "");
    static capability_evidence_c from_document(const json::value_c &o_raw,
                                               const std::string &s_path = "");

    std::vector<std::string> validate(const application_catalog_c &o_catalog) const;
    bool has_applicable_pass(const capability_claim_o &o_claim) const;
    json::value_c evidence_report(const application_catalog_c &o_catalog,
                                  const capability_actions_c &o_actions,
                                  const std::string &s_application = "",
                                  const std::string &s_mime = "",
                                  const std::string &s_action = "",
                                  const std::string &s_as_of = "") const;
    json::value_c coverage_report(const application_catalog_c &o_catalog,
                                  const capability_actions_c &o_actions,
                                  const std::string &s_mime = "",
                                  const std::string &s_as_of = "",
                                  int i_review_days = 365) const;
    json::value_c to_json() const;

    std::vector<capability_evidence_record_o> records;
    std::string s_path;
    int i_schema = CAPABILITY_EVIDENCE_SCHEMA;
};

std::string embedded_capability_evidence_json();

} // namespace filetype::catalog
