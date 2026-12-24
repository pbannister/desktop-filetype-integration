#pragma once

#include "desktop/desktop_application.h"
#include "mime/mime_index.h"
#include "util/json.h"

#include <map>
#include <string>
#include <vector>

namespace filetype::integration {

struct install_result_o {
    bool b_ok = false;
    bool b_dry_run = false;
    std::string s_manifest_path;
    std::string s_desktop_entry;
    std::string s_icon;
    int i_handler_mime_types = 0;
    int i_defaults_set = 0;
    int i_already_handled = 0;
    std::string s_nautilus_extension;
    std::vector<std::string> o_notes;
    std::vector<std::string> o_written_files;
    std::vector<std::vector<std::string>> o_commands;

    json::value_c to_json() const;
};

struct uninstall_result_o {
    bool b_ok = false;
    std::vector<std::string> o_removed_files;
    int i_restored_defaults = 0;
    int i_kept_user_defaults = 0;
    std::vector<std::string> o_notes;

    json::value_c to_json() const;
};

struct handler_status_o {
    bool b_installed = false;
    std::string s_manifest_path;
    std::string s_desktop_entry;
    bool b_desktop_entry_present = false;
    bool b_icon_present = false;
    int i_handler_mime_types = 0;
    int i_defaults_owned = 0;
    int i_unhandled_types = 0;
    int i_installed_applications = 0;
    bool b_nautilus_available = false;
    bool b_nautilus_installed = false;
    int i_catalog_applications = 0;
    std::vector<std::string> o_notes;

    json::value_c to_json() const;
};

std::vector<std::string> handler_mime_types(const mime::type_index_c &o_index);
std::string desktop_quote(const std::string &s_value);
std::string desktop_entry_text(const std::string &s_executable,
                               const std::vector<std::string> &o_mime_types);
std::string icon_text();
json::value_c read_manifest(bool &b_present);
bool nautilus_bindings_available();
bool update_desktop_database(const std::string &s_directory = "");

class mimeapps_editor_c {
public:
    explicit mimeapps_editor_c(const std::string &s_path = "");

    const std::string &path() const;
    std::string get(const std::string &s_mime) const;
    std::string entry(const std::string &s_mime) const;
    std::vector<std::string> types_with_default(const std::string &s_desktop_id) const;
    bool set(const std::string &s_mime, const std::string &s_desktop_id);
    bool save(std::string &s_backup, const std::string &s_backup_directory = "");

private:
    std::string line_key(const std::string &s_line) const;
    void load();
    void rebuild_default_index();
    std::pair<std::size_t, std::size_t> section_bounds(const std::string &s_section,
                                                       bool &b_found) const;

    std::string s_path_;
    std::string s_original_;
    std::vector<std::string> o_lines_;
    bool b_has_default_bounds_ = false;
    std::pair<std::size_t, std::size_t> o_default_bounds_ = {0, 0};
    std::map<std::string, std::size_t> o_default_index_;
};

install_result_o install_handler(const mime::type_index_c &o_index,
                                 const desktop::application_index_c &o_app_index,
                                 bool b_set_defaults = true, bool b_with_nautilus = true,
                                 bool b_dry_run = false);
uninstall_result_o uninstall_handler(bool b_dry_run = false);
handler_status_o handler_status(const mime::type_index_c &o_index,
                                const desktop::application_index_c &o_app_index);

}  // namespace filetype::integration
