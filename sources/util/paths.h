#pragma once

#include <string>
#include <vector>

namespace filetype::paths {

constexpr const char *PROGRAM_NAME = "gnome-filetype-integration";
constexpr const char *HANDLER_DESKTOP_ID = "filetype-handler.desktop";
constexpr const char *HANDLER_ICON_NAME = "filetype-chooser";
constexpr const char *MANIFEST_NAME = "handler-manifest.json";
constexpr const char *NAUTILUS_EXTENSION_NAME = "filetype-nautilus.so";

std::string home();
std::vector<std::string> data_dirs();
std::string data_home();
std::string config_home();
std::vector<std::string> config_dirs();
std::string cache_home();
std::vector<std::string> applications_dirs();
std::vector<std::string> metainfo_dirs();
std::vector<std::string> mime_data_dirs();
std::vector<std::string> mime_packages_dirs();
std::vector<std::string> mime_types_files();
std::string cache_dir();
std::string about_history_path();
std::string handler_manifest_path();
std::string handler_desktop_path();
std::string handler_icon_path();
std::string nautilus_extension_dir();
std::string nautilus_extension_path();
std::vector<std::string> mimeapps_files();
std::string writable_mimeapps_path();

}  // namespace filetype::paths
