#include "catalog/capability_actions.h"

#include "catalog/application_catalog.h"
#include "util/text.h"

#include <cctype>
#include <cstdlib>
#include <set>
#include <string>

namespace filetype::catalog {

namespace {

std::string require_string(const json::value_c &o_raw, const std::string &s_key,
                           const std::string &s_label) {
    const json::value_c *p_value = o_raw.member(s_key);
    if (nullptr == p_value || !p_value->is_string() || util::trim(p_value->as_string()).empty()) {
        throw catalog_error_c(s_label + ": " + s_key + " must be a non-empty string");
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

bool require_boolean(const json::value_c &o_raw, const std::string &s_key,
                     const std::string &s_label) {
    const json::value_c *p_value = o_raw.member(s_key);
    if (nullptr == p_value || !p_value->is_boolean()) {
        throw catalog_error_c(s_label + ": " + s_key + " must be true or false");
    }
    return p_value->as_boolean();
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

}  // namespace

json::value_c capability_intent_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("id", json::value_c::make_string(s_id));
    o_value.set_member("label", json::value_c::make_string(s_label));
    return o_value;
}

json::value_c capability_action_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("id", json::value_c::make_string(s_id));
    o_value.set_member("label", json::value_c::make_string(s_label));
    auto o_intents_value = json::value_c::make_array();
    for (const std::string &s_intent : o_intents) {
        o_intents_value.append_item(json::value_c::make_string(s_intent));
    }
    o_value.set_member("intents", o_intents_value);
    auto o_inputs_value = json::value_c::make_array();
    for (const std::string &s_condition : o_input_conditions) {
        o_inputs_value.append_item(json::value_c::make_string(s_condition));
    }
    o_value.set_member("input_conditions", o_inputs_value);
    auto o_outputs_value = json::value_c::make_array();
    for (const std::string &s_output : o_outputs) {
        o_outputs_value.append_item(json::value_c::make_string(s_output));
    }
    o_value.set_member("outputs", o_outputs_value);
    auto o_dependencies_value = json::value_c::make_array();
    for (const std::string &s_dependency : o_dependencies) {
        o_dependencies_value.append_item(json::value_c::make_string(s_dependency));
    }
    o_value.set_member("dependencies", o_dependencies_value);
    auto o_losses_value = json::value_c::make_array();
    for (const std::string &s_loss : o_conversion_losses) {
        o_losses_value.append_item(json::value_c::make_string(s_loss));
    }
    o_value.set_member("conversion_losses", o_losses_value);
    o_value.set_member("produces_separate_output", json::value_c::make_boolean(b_separate_output));
    return o_value;
}

capability_actions_c capability_actions_c::load(const std::string &s_path) {
    std::string s_actions_path = s_path;
    if (s_actions_path.empty()) {
        const char *s_override = std::getenv("FILETYPE_CAPABILITY_ACTIONS_FILE");
        if (nullptr != s_override && '\0' != s_override[0]) {
            s_actions_path = s_override;
        }
    }
    std::string s_text;
    std::string s_display_path;
    bool b_ok = false;
    if (!s_actions_path.empty()) {
        s_display_path = s_actions_path;
        s_text = util::read_text_file(s_actions_path, b_ok);
        if (!b_ok) {
            throw catalog_error_c("cannot read capability actions " + s_actions_path);
        }
    } else {
        s_display_path = "embedded:capability-actions.json";
        s_text = embedded_capability_actions_json();
    }
    json::value_c o_raw;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_raw, s_error)) {
        throw catalog_error_c("capability actions " + s_display_path +
                              " is not valid JSON: " + s_error);
    }
    return from_document(o_raw, s_display_path);
}

capability_actions_c capability_actions_c::from_document(const json::value_c &o_raw,
                                                         const std::string &s_path) {
    if (!o_raw.is_object()) {
        throw catalog_error_c("the capability actions root must be an object");
    }
    const json::value_c *p_schema = o_raw.member("schema");
    if (nullptr == p_schema || !p_schema->is_number() ||
        CAPABILITY_ACTIONS_SCHEMA != static_cast<int>(p_schema->as_number())) {
        throw catalog_error_c("unsupported capability actions schema");
    }
    if (nullptr != o_raw.member("updated")) {
        require_iso_date(o_raw, "updated", "capability actions");
    }
    const json::value_c *p_intents = o_raw.member("intents");
    if (nullptr == p_intents || !p_intents->is_array() || p_intents->items().empty()) {
        throw catalog_error_c("the capability actions have no intents list");
    }
    capability_actions_c o_actions;
    o_actions.s_path = s_path;
    o_actions.i_schema = CAPABILITY_ACTIONS_SCHEMA;
    std::set<std::string> o_seen_intents;
    int i_index = 0;
    for (const json::value_c &o_item : p_intents->items()) {
        std::string s_label = "intents[" + std::to_string(i_index) + "]";
        ++i_index;
        if (!o_item.is_object()) {
            throw catalog_error_c(s_label + " must be an object");
        }
        capability_intent_o o_intent;
        o_intent.s_id = require_string(o_item, "id", s_label);
        s_label = "intent " + o_intent.s_id;
        if (!o_seen_intents.insert(o_intent.s_id).second) {
            throw catalog_error_c("duplicate capability intent id: " + o_intent.s_id);
        }
        o_intent.s_label = require_string(o_item, "label", s_label);
        o_actions.intents.push_back(o_intent);
    }
    const json::value_c *p_actions = o_raw.member("actions");
    if (nullptr == p_actions || !p_actions->is_array() || p_actions->items().empty()) {
        throw catalog_error_c("the capability actions have no actions list");
    }
    std::set<std::string> o_seen_actions;
    i_index = 0;
    for (const json::value_c &o_item : p_actions->items()) {
        std::string s_label = "actions[" + std::to_string(i_index) + "]";
        ++i_index;
        if (!o_item.is_object()) {
            throw catalog_error_c(s_label + " must be an object");
        }
        capability_action_o o_action;
        o_action.s_id = require_string(o_item, "id", s_label);
        s_label = "action " + o_action.s_id;
        if (!o_seen_actions.insert(o_action.s_id).second) {
            throw catalog_error_c("duplicate capability action id: " + o_action.s_id);
        }
        o_action.s_label = require_string(o_item, "label", s_label);
        o_action.o_intents = require_string_array(o_item, "intents", s_label, false);
        std::set<std::string> o_action_intents;
        for (const std::string &s_intent : o_action.o_intents) {
            if (0 == o_seen_intents.count(s_intent)) {
                throw catalog_error_c(s_label + ": unknown intent " + s_intent);
            }
            if (!o_action_intents.insert(s_intent).second) {
                throw catalog_error_c(s_label + ": duplicate intent " + s_intent);
            }
        }
        o_action.o_input_conditions =
            require_string_array(o_item, "input_conditions", s_label, false);
        o_action.o_outputs = require_string_array(o_item, "outputs", s_label, false);
        o_action.o_dependencies = require_string_array(o_item, "dependencies", s_label, true);
        o_action.o_conversion_losses =
            require_string_array(o_item, "conversion_losses", s_label, true);
        o_action.b_separate_output = require_boolean(o_item, "produces_separate_output", s_label);
        o_actions.actions.push_back(o_action);
    }
    return o_actions;
}

const capability_action_o *capability_actions_c::get(const std::string &s_id) const {
    for (const auto &o_action : actions) {
        if (o_action.s_id == s_id) {
            return &o_action;
        }
    }
    return nullptr;
}

const capability_intent_o *capability_actions_c::get_intent(const std::string &s_id) const {
    for (const auto &o_intent : intents) {
        if (o_intent.s_id == s_id) {
            return &o_intent;
        }
    }
    return nullptr;
}

bool capability_actions_c::has_action(const std::string &s_id) const {
    return nullptr != get(s_id);
}

bool capability_actions_c::has_intent(const std::string &s_id) const {
    return nullptr != get_intent(s_id);
}

std::vector<std::string> capability_actions_c::action_ids() const {
    std::vector<std::string> o_ids;
    for (const auto &o_action : actions) {
        o_ids.push_back(o_action.s_id);
    }
    return o_ids;
}

std::vector<std::string> capability_actions_c::intent_ids() const {
    std::vector<std::string> o_ids;
    for (const auto &o_intent : intents) {
        o_ids.push_back(o_intent.s_id);
    }
    return o_ids;
}

json::value_c capability_actions_c::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("schema", json::value_c::make_int(i_schema));
    o_value.set_member("path", json::value_c::make_string(s_path));
    auto o_intents_value = json::value_c::make_array();
    for (const auto &o_intent : intents) {
        o_intents_value.append_item(o_intent.to_json());
    }
    o_value.set_member("intents", o_intents_value);
    auto o_actions_value = json::value_c::make_array();
    for (const auto &o_action : actions) {
        o_actions_value.append_item(o_action.to_json());
    }
    o_value.set_member("actions", o_actions_value);
    return o_value;
}

const capability_actions_c &embedded_capability_actions() {
    static const capability_actions_c ACTIONS = []() {
        json::value_c o_raw;
        std::string s_error;
        if (!json::value_c::parse(embedded_capability_actions_json(), o_raw, s_error)) {
            throw catalog_error_c("embedded capability actions are not valid JSON: " + s_error);
        }
        return capability_actions_c::from_document(o_raw, "embedded:capability-actions.json");
    }();
    return ACTIONS;
}

}  // namespace filetype::catalog
