#include "catalog/application_catalog.h"
#include "catalog/capability_actions.h"
#include "test_harness.h"
#include "util/json.h"
#include "util/text.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>

using namespace filetype;

namespace {

const char *ACTIONS_TEMPLATE = R"JSON({
  "schema": 1,
  "updated": "2026-12-24",
  "intents": [
    {"id": "view", "label": "View"}
  ],
  "actions": [{
    "id": "read",
    "label": "Read the document",
    "intents": ["view"],
    "input_conditions": ["The application can render the document."],
    "outputs": ["The document displayed on screen."],
    "dependencies": ["A renderer for the document format."],
    "conversion_losses": [],
    "produces_separate_output": false
  }]
})JSON";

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

std::string replace_once(std::string s_text, const std::string &s_from, const std::string &s_to) {
    const std::size_t u_found = s_text.find(s_from);
    if (std::string::npos != u_found) {
        s_text.replace(u_found, s_from.size(), s_to);
    }
    return s_text;
}

std::string replace_all(std::string s_text, const std::string &s_from,
                        const std::string &s_to) {
    std::size_t u_pos = 0;
    while (std::string::npos != (u_pos = s_text.find(s_from, u_pos))) {
        s_text.replace(u_pos, s_from.size(), s_to);
        u_pos += s_to.size();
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

catalog::capability_actions_c parse_actions(const std::string &s_text) {
    return catalog::capability_actions_c::from_document(parse_json(s_text), "test-actions");
}

void expect_bad_actions(const std::string &s_text, const std::string &s_needle) {
    bool b_failed = false;
    std::string s_message;
    try {
        parse_actions(s_text);
    } catch (const catalog::catalog_error_c &o_error) {
        b_failed = true;
        s_message = o_error.what();
    }
    EXPECT_TRUE(b_failed);
    EXPECT_CONTAINS(s_message, s_needle);
}

catalog::application_catalog_c parse_catalog(const std::string &s_text) {
    return catalog::application_catalog_c::from_document(parse_json(s_text), "test");
}

}  // namespace

int main() {
    const catalog::capability_actions_c o_actions = catalog::capability_actions_c::load();
    EXPECT_EQ(15u, o_actions.actions.size());
    const std::map<std::string, std::string> o_expected_actions = {
        {"read", "Read the document"},
        {"annotate", "Add notes or highlights"},
        {"edit-graphics", "Edit graphics"},
        {"reorder-pages", "Rearrange pages"},
        {"rotate-pages", "Rotate pages"},
        {"split-pages", "Save selected pages"},
        {"merge-documents", "Combine documents"},
        {"extract-text", "Extract text"},
        {"extract-images", "Extract embedded images"},
        {"render-pages", "Save whole pages as images"},
        {"recognize-text", "Make scanned pages searchable"},
        {"inspect-properties", "Examine document properties"},
        {"inspect-structure", "Check document structure"},
        {"repair", "Repair a damaged document"},
        {"present", "Present slides"}};
    for (const auto &o_pair : o_expected_actions) {
        const auto *p_action = o_actions.get(o_pair.first);
        EXPECT_TRUE(nullptr != p_action);
        if (p_action) {
            EXPECT_EQ(o_pair.second, p_action->s_label);
            EXPECT_TRUE(!p_action->o_intents.empty());
            EXPECT_TRUE(!p_action->o_input_conditions.empty());
            EXPECT_TRUE(!p_action->o_outputs.empty());
            EXPECT_TRUE(!p_action->o_dependencies.empty());
        }
    }
    const std::vector<std::string> o_intents = o_actions.intent_ids();
    EXPECT_EQ(std::string("view|edit|run|convert|inspect|extract|manage"),
              util::join(o_intents, "|"));
    for (const auto &s_intent : o_intents) {
        EXPECT_TRUE(o_actions.has_intent(s_intent));
    }
    EXPECT_FALSE(o_actions.has_intent("teleport"));

    const auto *p_extract = o_actions.get("extract-images");
    const auto *p_render = o_actions.get("render-pages");
    EXPECT_TRUE(nullptr != p_extract && nullptr != p_render);
    if (p_extract && p_render) {
        EXPECT_TRUE(p_extract->o_input_conditions != p_render->o_input_conditions);
        EXPECT_TRUE(p_extract->o_outputs != p_render->o_outputs);
        EXPECT_CONTAINS(util::join(p_extract->o_outputs, "|"), "Image files");
        EXPECT_CONTAINS(util::join(p_render->o_outputs, "|"), "page");
        EXPECT_TRUE(std::find(p_extract->o_intents.begin(), p_extract->o_intents.end(),
                              "extract") != p_extract->o_intents.end());
        EXPECT_TRUE(std::find(p_render->o_intents.begin(), p_render->o_intents.end(),
                              "convert") != p_render->o_intents.end());
    }

    const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
    EXPECT_TRUE(o_catalog.validate().empty());
    for (const auto &p_application : o_catalog.applications) {
        for (const auto &o_capability : p_application->o_capabilities) {
            const auto *p_action = o_actions.get(o_capability.s_action);
            EXPECT_TRUE(nullptr != p_action);
            if (p_action) {
                EXPECT_EQ(p_action->s_label, o_capability.label());
            }
        }
    }

    // The same action can be reused for another compatible format.
    const std::string s_epub =
        replace_all(CATALOG_TEMPLATE, "\"application/pdf\"", "\"application/epub+zip\"");
    const catalog::application_catalog_c o_epub = parse_catalog(s_epub);
    const auto p_epub_tool = o_epub.get("demo.tool");
    EXPECT_TRUE(nullptr != p_epub_tool && 1u == p_epub_tool->o_capabilities.size());
    if (p_epub_tool && !p_epub_tool->o_capabilities.empty()) {
        EXPECT_EQ(std::string("Extract text"), p_epub_tool->o_capabilities[0].label());
    }

    // Capability claims reject an action identifier outside the vocabulary.
    const std::string s_bad_action =
        replace_once(CATALOG_TEMPLATE, "\"action\": \"extract-text\"",
                     "\"action\": \"frobnicate\"");
    bool b_bad_action_failed = false;
    std::string s_bad_action_message;
    try {
        parse_catalog(s_bad_action);
    } catch (const catalog::catalog_error_c &o_error) {
        b_bad_action_failed = true;
        s_bad_action_message = o_error.what();
    }
    EXPECT_TRUE(b_bad_action_failed);
    EXPECT_CONTAINS(s_bad_action_message, "unknown action frobnicate");

    expect_bad_actions(replace_once(ACTIONS_TEMPLATE, "\"intents\": [\"view\"],",
                                    "\"intents\": [\"teleport\"],"),
                       "unknown intent teleport");
    expect_bad_actions(replace_once(ACTIONS_TEMPLATE, "\"id\": \"view\", \"label\": \"View\"",
                                    "\"id\": \"view\", \"label\": \"View\"},\n"
                                    "    {\"id\": \"view\", \"label\": \"Again\""),
                       "duplicate capability intent id");
    expect_bad_actions(replace_once(ACTIONS_TEMPLATE, "  }]\n}",
                                    "  }, {\n"
                                    "    \"id\": \"read\",\n"
                                    "    \"label\": \"Read again\",\n"
                                    "    \"intents\": [\"view\"],\n"
                                    "    \"input_conditions\": [\"The application can render the "
                                    "document.\"],\n"
                                    "    \"outputs\": [\"The document displayed on screen.\"],\n"
                                    "    \"dependencies\": [\"A renderer for the document "
                                    "format.\"],\n"
                                    "    \"conversion_losses\": [],\n"
                                    "    \"produces_separate_output\": false\n"
                                    "  }]\n}"),
                       "duplicate capability action id");
    expect_bad_actions(replace_once(ACTIONS_TEMPLATE,
                                    "    \"input_conditions\": [\"The application can render the "
                                    "document.\"],\n",
                                    ""),
                       "input_conditions");
    expect_bad_actions(replace_once(ACTIONS_TEMPLATE,
                                    "    \"outputs\": [\"The document displayed on screen.\"],\n",
                                    ""),
                       "outputs");
    expect_bad_actions(replace_once(ACTIONS_TEMPLATE,
                                    "    \"conversion_losses\": [],\n"
                                    "    \"produces_separate_output\": false\n",
                                    "    \"conversion_losses\": []\n"),
                       "produces_separate_output");
    expect_bad_actions(replace_once(ACTIONS_TEMPLATE, "\"2026-12-24\"", "\"2026-13-40\""), "date");

    const catalog::capability_actions_c o_parsed = parse_actions(ACTIONS_TEMPLATE);
    EXPECT_EQ(1u, o_parsed.actions.size());
    EXPECT_EQ(1u, o_parsed.intents.size());
    EXPECT_TRUE(o_parsed.to_json().is_object());

    return filetype_test::finish("capability-actions-test");
}
