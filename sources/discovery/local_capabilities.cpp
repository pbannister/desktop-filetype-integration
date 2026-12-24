#include "discovery/local_capabilities.h"

#include "catalog/capability_actions.h"
#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>
#include <sys/stat.h>

namespace filetype::discovery {

namespace {

std::string now_fingerprint(const std::string &s_value) {
    unsigned long long u_hash = 1469598103934665603ULL;
    for (const char c : s_value) {
        u_hash ^= static_cast<unsigned char>(c);
        u_hash *= 1099511628211ULL;
    }
    char s_buffer[32];
    std::snprintf(s_buffer, sizeof(s_buffer), "%016llx", u_hash);
    return s_buffer;
}

std::string checked_timestamp() {
    const std::time_t o_now = std::time(nullptr);
    struct tm o_local;
    ::localtime_r(&o_now, &o_local);
    char s_buffer[32];
    std::strftime(s_buffer, sizeof(s_buffer), "%Y-%m-%dT%H:%M:%S%z", &o_local);
    return s_buffer;
}

std::string first_version_line(const std::string &s_text) {
    for (const std::string &s_raw : util::split(s_text, '\n')) {
        const std::string s_line = util::trim(s_raw);
        if (!s_line.empty()) {
            return s_line.size() > 100 ? s_line.substr(0, 100) : s_line;
        }
    }
    return "";
}

std::string command_identity(const std::string &s_path) {
    struct stat o_status;
    if (0 != ::stat(s_path.c_str(), &o_status)) {
        return "";
    }
    return std::to_string(static_cast<long long>(o_status.st_size)) + ":" +
           std::to_string(static_cast<long long>(o_status.st_mtime)) + ":" + s_path.substr(0, 1);
}

std::string command_version(const std::string &s_path, const std::string &s_command) {
    for (const char *s_flag : {"--version", "-v"}) {
        const util::command_result_o o_result =
            util::run_command({s_path, s_flag}, {}, 2);
        if (o_result.b_started && !o_result.b_timed_out &&
            (0 == o_result.i_status || !o_result.s_output.empty() ||
             !o_result.s_error.empty())) {
            std::string s_line =
                first_version_line(o_result.s_output.empty() ? o_result.s_error
                                                             : o_result.s_output);
            if (!s_line.empty()) {
                return s_line;
            }
        }
    }
    (void)s_command;
    return "";
}

local_component_o inspect_component(const std::string &s_command) {
    local_component_o o_component;
    o_component.s_command = s_command;
    const std::string s_path = util::find_in_path(s_command);
    if (s_path.empty()) {
        return o_component;
    }
    o_component.b_available = true;
    o_component.s_identity = command_identity(s_path);
    o_component.s_version = command_version(s_path, s_command);
    if (o_component.s_identity.empty()) {
        o_component.b_available = false;
    }
    return o_component;
}

std::vector<std::string> component_names(const catalog::catalog_application_o &o_application,
                                         const catalog::capability_o &o_capability,
                                         const catalog::capability_actions_c &o_actions) {
    std::vector<std::string> o_commands;
    if ("poppler-utils" == o_application.s_id) {
        if ("extract-text" == o_capability.s_action) {
            o_commands.push_back("pdftotext");
        } else if ("extract-images" == o_capability.s_action) {
            o_commands.push_back("pdfimages");
        } else if ("inspect-properties" == o_capability.s_action) {
            o_commands.push_back("pdfinfo");
        } else if ("render-pages" == o_capability.s_action) {
            o_commands.push_back("pdftoppm");
        }
    } else if ("ocrmypdf" == o_application.s_id &&
               "recognize-text" == o_capability.s_action) {
        o_commands.push_back("ocrmypdf");
        o_commands.push_back("tesseract");
    } else if ("zathura" == o_application.s_id && "read" == o_capability.s_action) {
        o_commands.push_back("zathura");
    } else if (!o_application.s_binary.empty()) {
        o_commands.push_back(o_application.s_binary);
    }
    if (o_commands.empty()) {
        const catalog::capability_action_o *p_action = o_actions.get(o_capability.s_action);
        if (nullptr != p_action) {
            for (const std::string &s_dependency : p_action->o_dependencies) {
                const std::string s_lower = util::to_lower(s_dependency);
                if (s_lower.find("renderer") != std::string::npos ||
                    s_lower.find("engine") != std::string::npos) {
                    continue;
                }
            }
        }
    }
    return o_commands;
}

std::string cache_path(const std::string &s_cache_path) {
    if (!s_cache_path.empty()) {
        return s_cache_path;
    }
    const char *s_override = std::getenv("FILETYPE_CAPABILITY_CACHE_FILE");
    if (nullptr != s_override && '\0' != s_override[0]) {
        return s_override;
    }
    return default_cache_path();
}

std::string cache_key(const std::string &s_application, const std::string &s_mime,
                      const std::string &s_action) {
    return s_application + "|" + s_mime + "|" + s_action;
}

std::map<std::string, json::value_c> load_cache(const std::string &s_path) {
    std::map<std::string, json::value_c> o_values;
    bool b_ok = false;
    const std::string s_text = util::read_text_file(s_path, b_ok);
    if (!b_ok) {
        return o_values;
    }
    json::value_c o_root;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_root, s_error) || !o_root.is_object()) {
        return o_values;
    }
    const json::value_c *p_observations = o_root.member("observations");
    if (nullptr == p_observations || !p_observations->is_array()) {
        return o_values;
    }
    for (const auto &o_item : p_observations->items()) {
        if (!o_item.is_object()) {
            continue;
        }
        const std::string s_key = o_item.string_or("application") + "|" +
                                  o_item.string_or("mime") + "|" +
                                  o_item.string_or("action");
        o_values[s_key] = o_item;
    }
    return o_values;
}

bool write_cache(const std::string &s_path, const json::value_c &o_document) {
    const std::string s_parent = util::dirname(s_path);
    if (!s_parent.empty()) {
        std::string s_partial;
        for (const std::string &s_part : util::split(s_parent, '/')) {
            if (s_part.empty()) {
                if (s_partial.empty()) {
                    s_partial = "/";
                }
                continue;
            }
            if ("/" != s_partial && !s_partial.empty()) {
                s_partial += "/";
            }
            s_partial += s_part;
            ::mkdir(s_partial.c_str(), 0755);
        }
    }
    return util::write_text_atomic(s_path, o_document.to_text() + "\n", 0600);
}

local_observation_o observation_from_json(const json::value_c &o_item) {
    local_observation_o o_observation;
    o_observation.s_application = o_item.string_or("application");
    o_observation.s_mime = o_item.string_or("mime");
    o_observation.s_action = o_item.string_or("action");
    o_observation.s_status = o_item.string_or("status");
    o_observation.s_summary = o_item.string_or("summary");
    o_observation.s_fingerprint = o_item.string_or("fingerprint");
    o_observation.s_checked_at = o_item.string_or("checked_at");
    if (const json::value_c *p_missing = o_item.member("missing_components")) {
        if (p_missing->is_array()) {
            for (const auto &o_value : p_missing->items()) {
                if (o_value.is_string()) {
                    o_observation.o_missing_components.push_back(o_value.as_string());
                }
            }
        }
    }
    if (const json::value_c *p_reasons = o_item.member("reasons")) {
        if (p_reasons->is_array()) {
            for (const auto &o_value : p_reasons->items()) {
                if (o_value.is_string()) {
                    o_observation.o_reasons.push_back(o_value.as_string());
                }
            }
        }
    }
    if (const json::value_c *p_components = o_item.member("components")) {
        if (p_components->is_array()) {
            for (const auto &o_value : p_components->items()) {
                if (!o_value.is_object()) {
                    continue;
                }
                local_component_o o_component;
                o_component.s_command = o_value.string_or("command");
                const json::value_c *p_available = o_value.member("available");
                o_component.b_available = p_available && p_available->is_boolean() &&
                                          p_available->as_boolean();
                o_component.s_version = o_value.string_or("version");
                o_component.s_identity = o_value.string_or("identity");
                o_observation.o_components.push_back(o_component);
            }
        }
    }
    return o_observation;
}

}  // namespace

json::value_c local_component_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("command", json::value_c::make_string(s_command));
    o_value.set_member("available", json::value_c::make_boolean(b_available));
    o_value.set_member("version", json::value_c::make_string(s_version));
    o_value.set_member("identity", json::value_c::make_string(s_identity));
    return o_value;
}

json::value_c local_observation_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("application", json::value_c::make_string(s_application));
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("action", json::value_c::make_string(s_action));
    o_value.set_member("status", json::value_c::make_string(s_status));
    o_value.set_member("summary", json::value_c::make_string(s_summary));
    auto o_components_value = json::value_c::make_array();
    for (const local_component_o &o_component : o_components) {
        o_components_value.append_item(o_component.to_json());
    }
    o_value.set_member("components", o_components_value);
    auto o_missing_value = json::value_c::make_array();
    for (const std::string &s_command : o_missing_components) {
        o_missing_value.append_item(json::value_c::make_string(s_command));
    }
    o_value.set_member("missing_components", o_missing_value);
    auto o_reasons_value = json::value_c::make_array();
    for (const std::string &s_reason : o_reasons) {
        o_reasons_value.append_item(json::value_c::make_string(s_reason));
    }
    o_value.set_member("reasons", o_reasons_value);
    o_value.set_member("fingerprint", json::value_c::make_string(s_fingerprint));
    o_value.set_member("checked_at", json::value_c::make_string(s_checked_at));
    return o_value;
}

std::vector<std::string> required_commands(const catalog::catalog_application_o &o_application,
                                           const catalog::capability_o &o_capability,
                                           const catalog::capability_actions_c &o_actions) {
    return component_names(o_application, o_capability, o_actions);
}

std::string default_cache_path() {
    return paths::cache_dir() + "/capability-observations.json";
}

local_observation_o observe_claim(const catalog::catalog_application_o &o_application,
                                  const catalog::capability_o &o_capability,
                                  const catalog::capability_actions_c &o_actions,
                                  const std::string &s_checked_at) {
    local_observation_o o_observation;
    o_observation.s_application = o_application.s_id;
    o_observation.s_mime = o_capability.s_mime;
    o_observation.s_action = o_capability.s_action;
    o_observation.s_checked_at = s_checked_at.empty() ? checked_timestamp() : s_checked_at;
    o_observation.s_status = "unknown";
    const std::vector<std::string> o_commands =
        component_names(o_application, o_capability, o_actions);
    std::string s_identity_text;
    for (const std::string &s_command : o_commands) {
        local_component_o o_component = inspect_component(s_command);
        s_identity_text += s_command + "=" + o_component.s_identity + ";" +
                           o_component.s_version + "\n";
        if (!o_component.b_available) {
            o_observation.o_missing_components.push_back(s_command);
        }
        o_observation.o_components.push_back(o_component);
    }
    o_observation.s_fingerprint = now_fingerprint(s_identity_text);
    if (o_commands.empty()) {
        o_observation.s_status = "unknown";
        o_observation.s_summary = "No executable command is recorded for this operation.";
        o_observation.o_reasons.push_back(
            "The catalog entry does not identify a command to check on this machine.");
    } else if (!o_observation.o_missing_components.empty()) {
        o_observation.s_status = "unavailable";
        o_observation.s_summary = "Missing " + util::join(o_observation.o_missing_components, ", ") +
                                  ".";
        for (const std::string &s_command : o_observation.o_missing_components) {
            o_observation.o_reasons.push_back(s_command + " is not on PATH.");
        }
    } else {
        o_observation.s_status = "available";
        o_observation.s_summary = "All required commands are present.";
        for (const local_component_o &o_component : o_observation.o_components) {
            if (!o_component.s_version.empty()) {
                o_observation.o_reasons.push_back(o_component.s_command + ": " +
                                                  o_component.s_version);
            }
        }
    }
    return o_observation;
}

json::value_c discover_capabilities(const catalog::application_catalog_c &o_catalog,
                                    const catalog::capability_actions_c &o_actions,
                                    const std::string &s_mime, bool b_refresh,
                                    const std::string &s_cache_path) {
    const std::string s_path = cache_path(s_cache_path);
    const std::map<std::string, json::value_c> o_previous = load_cache(s_path);
    auto o_observations = json::value_c::make_array();
    int i_available = 0;
    int i_unavailable = 0;
    int i_unknown = 0;
    int i_changed = 0;
    for (const auto &p_application : o_catalog.applications) {
        for (const auto &o_capability : p_application->o_capabilities) {
            if (!s_mime.empty() && o_capability.s_mime != s_mime) {
                continue;
            }
            const local_observation_o o_observation =
                observe_claim(*p_application, o_capability, o_actions);
            auto o_value = o_observation.to_json();
            bool b_cached = false;
            auto o_previous_found =
                o_previous.find(cache_key(o_observation.s_application, o_observation.s_mime,
                                          o_observation.s_action));
            if (o_previous_found != o_previous.end()) {
                const std::string s_old_fingerprint =
                    o_previous_found->second.string_or("fingerprint");
                const std::string s_old_status = o_previous_found->second.string_or("status");
                if (s_old_fingerprint == o_observation.s_fingerprint &&
                    s_old_status == o_observation.s_status) {
                    b_cached = true;
                    o_value.set_member("cached", json::value_c::make_boolean(true));
                    o_value.set_member(
                        "checked_at",
                        json::value_c::make_string(
                            o_previous_found->second.string_or("checked_at")));
                } else {
                    ++i_changed;
                    o_value.set_member("changed", json::value_c::make_boolean(true));
                }
            }
            if (!b_cached) {
                o_value.set_member("cached", json::value_c::make_boolean(false));
            }
            if ("available" == o_observation.s_status) {
                ++i_available;
            } else if ("unavailable" == o_observation.s_status) {
                ++i_unavailable;
            } else {
                ++i_unknown;
            }
            o_observations.append_item(o_value);
        }
    }
    auto o_document = json::value_c::make_object();
    o_document.set_member("mime", json::value_c::make_string(s_mime));
    o_document.set_member("refreshed", json::value_c::make_boolean(b_refresh));
    o_document.set_member("cache_path", json::value_c::make_string(s_path));
    o_document.set_member("observations", o_observations);
    o_document.set_member("available", json::value_c::make_int(i_available));
    o_document.set_member("unavailable", json::value_c::make_int(i_unavailable));
    o_document.set_member("unknown", json::value_c::make_int(i_unknown));
    o_document.set_member("changed", json::value_c::make_int(i_changed));
    if (b_refresh) {
        write_cache(s_path, o_document);
    }
    return o_document;
}

json::value_c capability_status(const catalog::application_catalog_c &o_catalog,
                                const catalog::capability_actions_c &o_actions,
                                const std::string &s_mime, const std::string &s_cache_path) {
    const std::string s_path = cache_path(s_cache_path);
    const std::map<std::string, json::value_c> o_cached = load_cache(s_path);
    auto o_observations = json::value_c::make_array();
    int i_available = 0;
    int i_unavailable = 0;
    int i_unknown = 0;
    int i_missing = 0;
    int i_invalidated = 0;
    for (const auto &p_application : o_catalog.applications) {
        for (const auto &o_capability : p_application->o_capabilities) {
            if (!s_mime.empty() && o_capability.s_mime != s_mime) {
                continue;
            }
            auto o_found = o_cached.find(
                cache_key(p_application->s_id, o_capability.s_mime, o_capability.s_action));
            if (o_found == o_cached.end()) {
                ++i_missing;
                continue;
            }
            const local_observation_o o_cached_observation =
                observation_from_json(o_found->second);
            const local_observation_o o_current =
                observe_claim(*p_application, o_capability, o_actions,
                              o_cached_observation.s_checked_at);
            if (o_current.s_fingerprint != o_cached_observation.s_fingerprint ||
                o_current.s_status != o_cached_observation.s_status) {
                ++i_invalidated;
                ++i_missing;
                continue;
            }
            if ("available" == o_cached_observation.s_status) {
                ++i_available;
            } else if ("unavailable" == o_cached_observation.s_status) {
                ++i_unavailable;
            } else {
                ++i_unknown;
            }
            o_observations.append_item(o_found->second);
        }
    }
    auto o_document = json::value_c::make_object();
    o_document.set_member("mime", json::value_c::make_string(s_mime));
    o_document.set_member("cache_path", json::value_c::make_string(s_path));
    o_document.set_member("observations", o_observations);
    o_document.set_member("available", json::value_c::make_int(i_available));
    o_document.set_member("unavailable", json::value_c::make_int(i_unavailable));
    o_document.set_member("unknown", json::value_c::make_int(i_unknown));
    o_document.set_member("not_discovered", json::value_c::make_int(i_missing));
    o_document.set_member("invalidated", json::value_c::make_int(i_invalidated));
    return o_document;
}

}  // namespace filetype::discovery
