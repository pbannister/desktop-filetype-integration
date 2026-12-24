#pragma once

#include "mime/mime_index.h"
#include "util/json.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace filetype::desktop {

struct installed_application_o {
    std::string s_desktop_id;
    std::string s_name;
    std::string s_comment;
    std::string s_generic_name;
    std::string s_icon;
    std::string s_executable;
    std::string s_exec_line;
    bool b_terminal = false;
    std::vector<std::string> o_mime_types;
    std::vector<std::string> o_categories;
    bool b_no_display = false;
    bool b_hidden = false;
    std::string s_only_show_in;
    std::string s_not_show_in;
    std::string s_source_path;
    std::string s_flatpak_id;
    bool b_executable_available = true;
    std::string s_match_mime;
    std::string s_match_kind;

    std::string purpose() const;
    std::string visibility() const;
    std::vector<std::string> command_for(const std::string &s_path) const;
    json::value_c to_json() const;
};

std::map<std::string, std::string> parse_desktop_entry(const std::string &s_path);
std::string executable_from_command(const std::string &s_command);
std::vector<std::string> command_template(const std::string &s_exec_line);
std::vector<std::string> command_for_file(const std::string &s_exec_line,
                                          const std::string &s_path,
                                          const std::string &s_icon = "",
                                          const std::string &s_name = "",
                                          const std::string &s_source_path = "");
std::set<std::string> current_desktop_names();
std::map<std::string, std::string> appstream_homepages();
std::string application_homepage(const installed_application_o &o_application);
bool entry_is_visible(const std::map<std::string, std::string> &o_values);

std::map<std::string, installed_application_o> discover_desktop_entries(
    const std::vector<std::string> &o_data_dirs = {},
    const std::string &s_data_home = "");

struct mime_defaults_o {
    std::map<std::string, std::vector<std::string>> o_defaults;
    std::map<std::string, std::vector<std::string>> o_added;
    std::map<std::string, std::vector<std::string>> o_removed;
    std::vector<std::string> o_sources;

    std::vector<std::string> defaults_for(const std::string &s_mime) const;
    std::string default_for(const std::string &s_mime) const;
};

std::map<std::string, std::map<std::string, std::vector<std::string>>> read_mimeapps(
    const std::string &s_path);
mime_defaults_o read_mime_defaults(const std::vector<std::string> &o_files = {});
std::string gio_default_for_mime(const std::string &s_mime);

class application_index_c {
public:
    explicit application_index_c(const mime::type_index_c &o_index,
                                 bool b_use_gio = true);
    application_index_c(const mime::type_index_c &o_index,
                        const std::map<std::string, installed_application_o> &o_entries,
                        const mime_defaults_o &o_defaults, bool b_use_gio = true);

    const installed_application_o *entry(const std::string &s_desktop_id) const;
    const installed_application_o *default_for(const std::string &s_mime) const;
    std::string default_id_for(const std::string &s_mime) const;
    std::vector<installed_application_o> for_mime(const std::string &s_mime,
                                                  bool b_include_unavailable = true) const;
    bool has_default(const std::string &s_mime) const;
    bool has_any_handler(const std::string &s_mime) const;
    std::vector<std::string> unhandled_types() const;
    std::vector<installed_application_o> visible_applications() const;
    std::set<std::string> installed_catalog_ids() const;

    const mime::type_index_c &types() const;
    const std::map<std::string, installed_application_o> &entries() const;
    const mime_defaults_o &defaults() const;
    bool use_gio() const;

private:
    std::vector<std::string> default_candidates(const std::string &s_mime) const;
    std::vector<std::string> listed_defaults(const std::string &s_mime) const;

    const mime::type_index_c &o_types_;
    std::map<std::string, installed_application_o> o_entries_;
    mime_defaults_o o_defaults_;
    bool b_use_gio_ = true;
    std::map<std::string, std::vector<std::string>> o_by_mime_;
    mutable std::map<std::string, std::string> o_gio_defaults_;
};

}  // namespace filetype::desktop
