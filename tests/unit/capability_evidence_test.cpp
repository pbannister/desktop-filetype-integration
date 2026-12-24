#include "catalog/application_catalog.h"
#include "catalog/capability_evidence.h"
#include "test_harness.h"
#include "util/json.h"
#include "util/text.h"

#include <set>
#include <string>

using namespace filetype;

namespace {

const char *CATALOG_TEMPLATE = R"JSON({
  "schema": 1,
  "applications": [{
    "id": "demo.tool",
    "name": "Demo Tool",
    "purpose": "Extracts text from files.",
    "kind": "cli",
    "maturity": "stable",
    "popularity": 10,
    "usefulness": "general",
    "roles": ["extract"],
    "handles": {"mime": ["application/pdf"]},
    "install": {"apt": "demo-tool"},
    "capabilities": [{
      "mime": "application/pdf",
      "action": "extract-text",
      "support": "native",
      "evidence": "curated",
      "detail": "Extracts text from the document."
    }]
  }]
})JSON";

const char *DOCUMENTED_RECORD = R"JSON({
  "id": "demo-manual",
  "claim": {
    "application": "demo.tool",
    "mime": "application/pdf",
    "action": "extract-text"
  },
  "classification": "documented",
  "summary": "The manual describes text extraction.",
  "versions": ["all"],
  "conditions": [],
  "dependencies": [],
  "limitations": [],
  "documentation": {
    "publisher": "Demo",
    "title": "Demo manual",
    "reference": "demo(1)",
    "section": "DESCRIPTION",
    "source_version": "1.0"
  },
  "review": {
    "status": "reviewed",
    "date": "2026-12-24",
    "unresolved_discrepancies": [],
    "supersedes": []
  }
})JSON";

const char *TESTED_RECORD = R"JSON({
  "id": "demo-test",
  "claim": {
    "application": "demo.tool",
    "mime": "application/pdf",
    "action": "extract-text"
  },
  "classification": "tested",
  "summary": "The tool printed the expected words.",
  "versions": ["1.0"],
  "conditions": ["One selectable page"],
  "dependencies": ["demo-tool"],
  "limitations": [],
  "verification": {
    "procedure": "pdf-text-extraction",
    "fixture": "pdf-selectable-text",
    "software_version": "1.0",
    "environment": "Ubuntu 26.04",
    "date": "2026-12-24",
    "expected": "The expected words appear in reading order.",
    "observation": "All words appeared in reading order.",
    "outcome": "passed",
    "diagnostics": []
  },
  "review": {
    "status": "reviewed",
    "date": "2026-12-24",
    "unresolved_discrepancies": [],
    "supersedes": []
  }
})JSON";

std::string replace_once(std::string s_text, const std::string &s_from, const std::string &s_to) {
    const std::size_t u_found = s_text.find(s_from);
    if (std::string::npos != u_found) {
        s_text.replace(u_found, s_from.size(), s_to);
    }
    return s_text;
}

json::value_c parse_json(const std::string &s_text) {
    json::value_c o_value;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_value, s_error)) {
        throw catalog::catalog_error_c("bad test JSON: " + s_error);
    }
    return o_value;
}

catalog::application_catalog_c catalog_with_evidence(const std::string &s_evidence) {
    std::string s_text = CATALOG_TEMPLATE;
    s_text =
        replace_once(s_text, "\"evidence\": \"curated\"", "\"evidence\": \"" + s_evidence + "\"");
    return catalog::application_catalog_c::from_document(parse_json(s_text), "test");
}

catalog::capability_evidence_c parse_evidence(const std::string &s_records) {
    const std::string s_text = "{\"schema\": 1, \"records\": [" + s_records + "]}";
    return catalog::capability_evidence_c::from_document(parse_json(s_text), "test-evidence");
}

catalog::capability_evidence_c parse_bad_evidence(const std::string &s_records,
                                                  const std::string &s_needle) {
    bool b_failed = false;
    std::string s_message;
    try {
        parse_evidence(s_records);
    } catch (const catalog::catalog_error_c &o_error) {
        b_failed = true;
        s_message = o_error.what();
    }
    EXPECT_TRUE(b_failed);
    EXPECT_CONTAINS(s_message, s_needle);
    return catalog::capability_evidence_c{};
}

} // namespace

int main() {
    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    const catalog::capability_evidence_c o_evidence = catalog::capability_evidence_c::load();
    EXPECT_TRUE(!o_evidence.records.empty());
    EXPECT_TRUE(o_evidence.validate(o_catalog).empty());
    int i_extract_records = 0;
    std::set<std::string> o_classifications;
    for (const auto &o_record : o_evidence.records) {
        if ("poppler-utils" == o_record.o_claim.s_application &&
            "application/pdf" == o_record.o_claim.s_mime &&
            "extract-text" == o_record.o_claim.s_action) {
            ++i_extract_records;
            o_classifications.insert(o_record.s_classification);
        }
    }
    EXPECT_TRUE(2 <= i_extract_records);
    EXPECT_TRUE(0 < o_classifications.count("documented"));
    EXPECT_TRUE(0 < o_classifications.count("advertised"));

    // Existing curated claims stay valid when no separate record exists.
    const catalog::application_catalog_c o_curated = catalog_with_evidence("curated");
    EXPECT_TRUE(parse_evidence("").validate(o_curated).empty());

    // Other claim labels need a reviewed record of the same classification.
    const catalog::application_catalog_c o_tested = catalog_with_evidence("tested");
    const std::string s_missing_test = util::join(parse_evidence("").validate(o_tested), "|");
    EXPECT_CONTAINS(s_missing_test, "capabilities");
    EXPECT_CONTAINS(s_missing_test, "tested");
    const std::string s_documented_only =
        util::join(parse_evidence(DOCUMENTED_RECORD).validate(o_tested), "|");
    EXPECT_CONTAINS(s_documented_only, "capabilities");
    EXPECT_CONTAINS(s_documented_only, "tested");

    const catalog::capability_evidence_c o_passing = parse_evidence(TESTED_RECORD);
    EXPECT_TRUE(o_passing.validate(o_tested).empty());
    catalog::capability_claim_o o_claim{"demo.tool", "application/pdf", "extract-text"};
    EXPECT_TRUE(o_passing.has_applicable_pass(o_claim));
    EXPECT_FALSE(o_passing.has_applicable_pass({"demo.tool", "application/pdf", "read"}));

    const std::string s_failed_record =
        replace_once(TESTED_RECORD, "\"outcome\": \"passed\"", "\"outcome\": \"failed\"");
    const catalog::capability_evidence_c o_failed = parse_evidence(s_failed_record);
    const std::string s_failed_errors = util::join(o_failed.validate(o_tested), "|");
    EXPECT_CONTAINS(s_failed_errors, "capabilities");
    EXPECT_FALSE(o_failed.has_applicable_pass(o_claim));
    const std::string s_pending_record =
        replace_once(TESTED_RECORD, "\"status\": \"reviewed\"", "\"status\": \"pending\"");
    const catalog::capability_evidence_c o_pending = parse_evidence(s_pending_record);
    EXPECT_TRUE(!o_pending.validate(o_tested).empty());
    EXPECT_FALSE(o_pending.has_applicable_pass(o_claim));

    // Contradictory results remain separate records for the same claim.
    const std::string s_failed_other =
        replace_once(s_failed_record, "\"id\": \"demo-test\"", "\"id\": \"demo-test-retry\"");
    const catalog::capability_evidence_c o_contradictory =
        parse_evidence(std::string(TESTED_RECORD) + "," + s_failed_other);
    EXPECT_EQ(2u, o_contradictory.records.size());
    EXPECT_TRUE(o_contradictory.validate(o_curated).empty());
    EXPECT_TRUE(o_contradictory.has_applicable_pass(o_claim));
    if (2u == o_contradictory.records.size()) {
        EXPECT_EQ(std::string("passed"), o_contradictory.records[0].o_verification->s_outcome);
        EXPECT_EQ(std::string("failed"), o_contradictory.records[1].o_verification->s_outcome);
    }

    // Malformed records name the record and the rejected field.
    parse_bad_evidence(std::string(DOCUMENTED_RECORD) + "," + DOCUMENTED_RECORD, "duplicate");
    parse_bad_evidence(replace_once(DOCUMENTED_RECORD, "\"documented\"", "\"rumor\""),
                       "classification");
    parse_bad_evidence(replace_once(TESTED_RECORD, "\"passed\"", "\"maybe\""), "outcome");
    parse_bad_evidence(replace_once(DOCUMENTED_RECORD,
                                    "\"summary\": \"The manual describes text extraction.\",", ""),
                       "summary");
    parse_bad_evidence(replace_once(DOCUMENTED_RECORD,
                                    "\"documentation\": {\n    \"publisher\": \"Demo\",\n"
                                    "    \"title\": \"Demo manual\",\n"
                                    "    \"reference\": \"demo(1)\",\n"
                                    "    \"section\": \"DESCRIPTION\",\n"
                                    "    \"source_version\": \"1.0\"\n  },",
                                    ""),
                       "documentation");
    parse_bad_evidence(replace_once(TESTED_RECORD, "\"fixture\": \"pdf-selectable-text\",", ""),
                       "fixture");
    parse_bad_evidence(replace_once(TESTED_RECORD, "\"outcome\": \"passed\",", ""), "outcome");
    parse_bad_evidence(replace_once(DOCUMENTED_RECORD, "\"2026-12-24\"", "\"2026-13-40\""), "date");
    parse_bad_evidence(replace_once(DOCUMENTED_RECORD, "\"reference\": \"demo(1)\",",
                                    "\"url\": \"ftp://example.org/manual\","),
                       "URL");
    parse_bad_evidence(replace_once(DOCUMENTED_RECORD, "\"supersedes\": []",
                                    "\"supersedes\": [\"missing-record\"]"),
                       "supersedes");

    // A claim must match an application, MIME type, and action in the catalog.
    const std::string s_orphan = replace_once(DOCUMENTED_RECORD, "\"application\": \"demo.tool\"",
                                              "\"application\": \"missing.tool\"");
    const std::string s_orphan_errors =
        util::join(parse_evidence(s_orphan).validate(o_curated), "|");
    EXPECT_CONTAINS(s_orphan_errors, "orphan");
    const std::string s_missing_action =
        replace_once(DOCUMENTED_RECORD, "\"action\": \"extract-text\"", "\"action\": \"read\"");
    const std::string s_action_errors =
        util::join(parse_evidence(s_missing_action).validate(o_curated), "|");
    EXPECT_CONTAINS(s_action_errors, "orphan");

    return filetype_test::finish("capability-evidence-test");
}
