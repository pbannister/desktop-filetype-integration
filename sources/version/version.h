#pragma once

#include <string>

namespace filetype::version {

const char *version_string();
int version_build_counter();
std::string version_line(const std::string &s_program = "filetype");

}  // namespace filetype::version
