#pragma once

#include <string>

namespace filetype::tools {

int gtk_chooser_run(const std::string &s_path, bool b_self_test = false);
bool gtk_chooser_available();

}  // namespace filetype::tools
