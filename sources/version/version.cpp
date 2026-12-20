#include "version/version.h"

#include "version_info.h"

namespace filetype::version {

const char *version_string() {
    return VERSION_STRING_VALUE;
}

int version_build_counter() {
    return VERSION_BUILD_COUNTER_VALUE;
}

std::string version_line(const std::string &s_program) {
    return s_program + " " + version_string() + " (build " +
           std::to_string(version_build_counter()) + ")";
}

}  // namespace filetype::version
