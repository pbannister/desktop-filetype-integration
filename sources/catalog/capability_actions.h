#pragma once

#include "util/json.h"

#include <string>
#include <vector>

namespace filetype::catalog {

constexpr int CAPABILITY_ACTIONS_SCHEMA = 1;

struct capability_intent_o {
    std::string s_id;
    std::string s_label;

    json::value_c to_json() const;
};

struct capability_action_o {
    std::string s_id;
    std::string s_label;
    std::vector<std::string> o_intents;
    std::vector<std::string> o_input_conditions;
    std::vector<std::string> o_outputs;
    std::vector<std::string> o_dependencies;
    std::vector<std::string> o_conversion_losses;
    bool b_separate_output = false;

    json::value_c to_json() const;
};

class capability_actions_c {
public:
    static capability_actions_c load(const std::string &s_path = "");
    static capability_actions_c from_document(const json::value_c &o_raw,
                                              const std::string &s_path = "");

    const capability_action_o *get(const std::string &s_id) const;
    const capability_intent_o *get_intent(const std::string &s_id) const;
    bool has_action(const std::string &s_id) const;
    bool has_intent(const std::string &s_id) const;
    std::vector<std::string> action_ids() const;
    std::vector<std::string> intent_ids() const;
    json::value_c to_json() const;

    std::vector<capability_action_o> actions;
    std::vector<capability_intent_o> intents;
    std::string s_path;
    int i_schema = CAPABILITY_ACTIONS_SCHEMA;
};

const capability_actions_c &embedded_capability_actions();
std::string embedded_capability_actions_json();

}  // namespace filetype::catalog
