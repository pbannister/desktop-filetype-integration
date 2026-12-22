#include "clues/file_clues.h"

#include "mime/mime_index.h"
#include "util/text.h"
#include "util/zip_reader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <set>
#include <sys/stat.h>

namespace filetype::clues {

namespace {

constexpr std::size_t HEADER_BYTES = 512;
constexpr std::uint64_t MAX_CONTAINER_BYTES = 64ULL * 1024 * 1024;
constexpr std::size_t MAX_ZIP_MEMBERS = 2000;
constexpr std::size_t MAX_MIMETYPE_BYTES = 256;
constexpr std::size_t ZIP_EOCD_SEARCH_BYTES = 65536 + 22;
constexpr std::uint16_t ZIP64_UINT16 = 0xFFFF;
constexpr std::uint32_t ZIP64_UINT32 = 0xFFFFFFFFU;

bool is_generic_content_type(const std::string &s_mime) {
    return s_mime.empty() || "application/octet-stream" == s_mime ||
           "application/x-empty" == s_mime || "inode/x-empty" == s_mime ||
           "application/zip" == s_mime;
}

std::string read_header(const std::string &s_path) {
    if (!util::path_is_file(s_path)) {
        return "";
    }
    std::ifstream o_stream(s_path, std::ios::binary);
    if (!o_stream) {
        return "";
    }
    std::string s_header(HEADER_BYTES, '\0');
    o_stream.read(s_header.data(), static_cast<std::streamsize>(HEADER_BYTES));
    s_header.resize(static_cast<std::size_t>(o_stream.gcount()));
    return s_header;
}

clue_o filename_clue(const std::string &s_path, const std::string &s_extension_mime) {
    const std::string s_basename = util::basename(s_path);
    const std::string s_lower = util::to_lower(s_basename);
    if (s_lower.empty()) {
        return {};
    }
    const bool b_generic_extension =
        s_extension_mime.empty() || "text/plain" == s_extension_mime ||
        "application/octet-stream" == s_extension_mime ||
        "application/x-empty" == s_extension_mime || "inode/x-empty" == s_extension_mime;
    clue_o o_clue;
    o_clue.s_kind = "filename";
    if ("makefile" == s_lower || "gnumakefile" == s_lower || "bsdmakefile" == s_lower ||
        util::starts_with(s_lower, "makefile.") || util::starts_with(s_lower, "gnumakefile.")) {
        o_clue.s_value = "makefile";
        o_clue.s_label = "Makefile build file";
        o_clue.s_description = "The name Makefile is a build recipe.";
        o_clue.s_match_label = "Makefile build files";
        o_clue.d_confidence = 0.9;
        return o_clue;
    }
    if ("dockerfile" == s_lower || "containerfile" == s_lower ||
        util::starts_with(s_lower, "dockerfile.") || util::starts_with(s_lower, "containerfile.")) {
        o_clue.s_value = "dockerfile";
        o_clue.s_label = "Container recipe";
        o_clue.s_description = "The name Dockerfile or Containerfile is a container build recipe.";
        o_clue.s_match_label = "Dockerfile container recipes";
        o_clue.d_confidence = 0.9;
        return o_clue;
    }
    if ("cmakelists.txt" == s_lower) {
        o_clue.s_value = "cmake";
        o_clue.s_label = "CMake build file";
        o_clue.s_description = "The name CMakeLists.txt is a CMake build recipe.";
        o_clue.s_match_label = "CMake build files";
        o_clue.d_confidence = 0.9;
        return o_clue;
    }
    static const std::set<std::string> BUILD_NAMES = {
        "justfile", "taskfile.yml", "meson.build", "build.ninja", "sconstruct",
        "meson_options.txt"};
    if (BUILD_NAMES.count(s_lower) > 0) {
        o_clue.s_value = "build";
        o_clue.s_label = "Build recipe";
        o_clue.s_description = "The name " + s_basename + " is a build recipe.";
        o_clue.s_match_label = "build recipes";
        o_clue.d_confidence = 0.85;
        return o_clue;
    }
    static const std::set<std::string> DOCUMENTATION_NAMES = {
        "readme", "license", "licence", "copying", "changelog", "changes", "authors",
        "contributing", "notice", "install", "news"};
    const std::string s_stem = s_lower.substr(0, s_lower.find('.'));
    if (b_generic_extension && (DOCUMENTATION_NAMES.count(s_lower) > 0 ||
                                DOCUMENTATION_NAMES.count(s_stem) > 0)) {
        o_clue.s_value = "documentation";
        o_clue.s_label = "Documentation file";
        o_clue.s_description = "The name " + s_basename + " is conventionally project documentation.";
        o_clue.s_match_label = "project documentation";
        o_clue.d_confidence = 0.75;
        return o_clue;
    }
    static const std::set<std::string> SHELL_CONFIG = {
        ".bashrc", ".bash_profile", ".bash_login", ".bash_logout", ".profile", ".zshrc",
        ".zprofile", ".zshenv", ".zlogin", ".kshrc", "config.fish"};
    if (SHELL_CONFIG.count(s_lower) > 0) {
        o_clue.s_value = "shell-config";
        o_clue.s_label = "Shell configuration";
        o_clue.s_description = "The name " + s_basename + " is a shell startup or configuration file.";
        o_clue.s_match_label = "shell configuration files";
        o_clue.d_confidence = 0.85;
        return o_clue;
    }
    static const std::set<std::string> GIT_NAMES = {
        ".gitconfig", ".gitignore", ".gitattributes", ".gitmodules"};
    if (GIT_NAMES.count(s_lower) > 0) {
        o_clue.s_value = "git";
        o_clue.s_label = "Git configuration";
        o_clue.s_description = "The name " + s_basename + " is a Git configuration or metadata file.";
        o_clue.s_match_label = "Git configuration files";
        o_clue.d_confidence = 0.85;
        return o_clue;
    }
    if (".env" == s_lower || util::starts_with(s_lower, ".env.")) {
        o_clue.s_value = "environment";
        o_clue.s_label = "Environment file";
        o_clue.s_description = "The name " + s_basename + " is an environment variable file.";
        o_clue.s_match_label = "environment files";
        o_clue.d_confidence = 0.8;
        return o_clue;
    }
    return {};
}

struct shebang_family_o {
    std::string s_family;
    std::string s_mime;
    std::string s_label;
};

bool is_versioned_interpreter(const std::string &s_name, const std::string &s_base) {
    if (!util::starts_with(s_name, s_base)) {
        return false;
    }
    for (std::size_t u_at = s_base.size(); u_at < s_name.size(); ++u_at) {
        const char c = s_name[u_at];
        if (!std::isdigit(static_cast<unsigned char>(c)) && '.' != c) {
            return false;
        }
    }
    return true;
}

bool is_env_assignment(const std::string &s_token) {
    const std::size_t u_equals = s_token.find('=');
    if (std::string::npos == u_equals || 0 == u_equals ||
        std::isdigit(static_cast<unsigned char>(s_token[0]))) {
        return false;
    }
    for (std::size_t u_index = 0; u_index < u_equals; ++u_index) {
        const char c = s_token[u_index];
        if (!(std::isalnum(static_cast<unsigned char>(c)) || '_' == c)) {
            return false;
        }
    }
    return true;
}

shebang_family_o shebang_family(const std::string &s_program) {
    const std::string s_lower = util::to_lower(s_program);
    static const std::set<std::string> SHELLS = {"bash", "sh", "dash", "zsh", "ksh", "mksh",
                                                 "fish", "csh", "tcsh", "ash"};
    if (is_versioned_interpreter(s_lower, "python") ||
        is_versioned_interpreter(s_lower, "pypy")) {
        return {"python", "text/x-python", "Python script"};
    }
    if (SHELLS.count(s_lower) > 0) {
        return {"shell", "application/x-shellscript", "shell script"};
    }
    if ("perl" == s_lower || "perl5" == s_lower) {
        return {"perl", "application/x-perl", "Perl script"};
    }
    if ("ruby" == s_lower || "jruby" == s_lower) {
        return {"ruby", "application/x-ruby", "Ruby script"};
    }
    if ("node" == s_lower || "nodejs" == s_lower || "deno" == s_lower || "bun" == s_lower ||
        "ts-node" == s_lower) {
        return {"javascript", "text/javascript", "JavaScript program"};
    }
    if ("php" == s_lower) {
        return {"php", "application/x-php", "PHP script"};
    }
    if ("lua" == s_lower || "luajit" == s_lower) {
        return {"lua", "text/x-lua", "Lua script"};
    }
    if ("awk" == s_lower || "gawk" == s_lower || "mawk" == s_lower || "nawk" == s_lower) {
        return {"awk", "application/x-awk", "awk script"};
    }
    if ("rscript" == s_lower) {
        return {"r", "text/x-r", "R script"};
    }
    if ("pwsh" == s_lower || "powershell" == s_lower) {
        return {"powershell", "application/x-powershell", "PowerShell script"};
    }
    return {util::slugify(s_program), "", s_program + " script"};
}

clue_o shebang_clue(const std::string &s_path, const std::string &s_header) {
    (void)s_path;
    if (2 > s_header.size() || '#' != s_header[0] || '!' != s_header[1]) {
        return {};
    }
    std::string s_first = s_header.substr(0, s_header.find('\n'));
    if (std::string::npos != s_first.find('\0')) {
        return {};
    }
    if (!s_first.empty() && '\r' == s_first.back()) {
        s_first.pop_back();
    }
    const std::string s_line = util::trim(s_first);
    if (2 > s_line.size()) {
        return {};
    }
    const std::vector<std::string> o_tokens = util::shell_split(util::trim(s_line.substr(2)));
    if (o_tokens.empty()) {
        return {};
    }
    auto last_segment = [](const std::string &s_value) {
        const std::size_t u_slash = s_value.rfind('/');
        return (std::string::npos == u_slash) ? s_value : s_value.substr(u_slash + 1);
    };
    auto first_command = [&last_segment](const std::string &s_text) {
        for (const std::string &s_token : util::shell_split(s_text)) {
            if (s_token.empty() || '-' == s_token[0] || is_env_assignment(s_token)) {
                continue;
            }
            return last_segment(s_token);
        }
        return std::string();
    };
    std::string s_interpreter = last_segment(o_tokens[0]);
    if ("env" == s_interpreter) {
        s_interpreter.clear();
        bool b_skip_next = false;
        bool b_split_next = false;
        for (std::size_t u_index = 1; u_index < o_tokens.size(); ++u_index) {
            const std::string &s_token = o_tokens[u_index];
            if (b_skip_next) {
                b_skip_next = false;
                continue;
            }
            if (b_split_next) {
                b_split_next = false;
                s_interpreter = first_command(s_token);
                if (!s_interpreter.empty()) {
                    break;
                }
                continue;
            }
            if ("-u" == s_token || "--unset" == s_token || "-C" == s_token ||
                "--chdir" == s_token || "-a" == s_token || "--argv0" == s_token) {
                b_skip_next = true;
                continue;
            }
            if ("-S" == s_token || "--split-string" == s_token) {
                b_split_next = true;
                continue;
            }
            if (util::starts_with(s_token, "--split-string=")) {
                s_interpreter = first_command(s_token.substr(15));
                if (!s_interpreter.empty()) {
                    break;
                }
                continue;
            }
            if (util::starts_with(s_token, "-S") && 2 < s_token.size()) {
                s_interpreter = first_command(s_token.substr(2));
                if (!s_interpreter.empty()) {
                    break;
                }
                continue;
            }
            if ('-' == s_token[0] || is_env_assignment(s_token)) {
                continue;
            }
            s_interpreter = last_segment(s_token);
            break;
        }
    }
    if (s_interpreter.empty()) {
        return {};
    }
    const shebang_family_o o_family = shebang_family(s_interpreter);
    clue_o o_clue;
    o_clue.s_kind = "shebang";
    o_clue.s_value = o_family.s_family;
    o_clue.s_label = o_family.s_label;
    o_clue.s_description = "The #! line asks " + s_interpreter + " to run this file.";
    o_clue.s_match_label = o_family.s_label + "s run by " + o_family.s_family;
    o_clue.s_mime = o_family.s_mime;
    o_clue.d_confidence = 0.88;
    return o_clue;
}

clue_o container_clue(const std::string &s_path, const std::string &s_magic_mime) {
    if (!is_generic_content_type(s_magic_mime)) {
        return {};
    }
    struct stat o_status;
    if (0 != ::stat(s_path.c_str(), &o_status) || 0 > o_status.st_size ||
        static_cast<std::uint64_t>(o_status.st_size) > MAX_CONTAINER_BYTES) {
        return {};
    }
    util::zip_archive_c o_archive;
    std::string s_error;
    if (!o_archive.load_file_bounded(s_path, MAX_CONTAINER_BYTES, MAX_ZIP_MEMBERS, s_error)) {
        return {};
    }
    std::set<std::string> o_names;
    for (const util::zip_entry_o &o_entry : o_archive.entries()) {
        o_names.insert(o_entry.s_name);
    }
    auto make_clue = [](const char *s_value, const char *s_label, const std::string &s_description,
                        const char *s_match_label, const char *s_mime, double d_confidence) {
        clue_o o_clue;
        o_clue.s_kind = "container";
        o_clue.s_value = s_value;
        o_clue.s_label = s_label;
        o_clue.s_description = s_description;
        o_clue.s_match_label = s_match_label;
        o_clue.s_mime = s_mime;
        o_clue.d_confidence = d_confidence;
        return o_clue;
    };
    if (o_names.count("mimetype") > 0) {
        const util::zip_entry_o *p_entry = o_archive.find("mimetype");
        if (nullptr != p_entry && 0 == (p_entry->u_flags & 0x1) &&
            MAX_MIMETYPE_BYTES >= p_entry->u_size_uncompressed &&
            !util::ends_with(p_entry->s_name, "/")) {
            std::string s_raw;
            if (o_archive.extract(*p_entry, s_raw, s_error) &&
                MAX_MIMETYPE_BYTES >= s_raw.size()) {
                const std::string s_declared = mime::normalize_mime(util::trim(s_raw));
                if ("application/epub+zip" == s_declared) {
                    return make_clue("epub", "EPUB ebook",
                                     "The ZIP container's mimetype entry says EPUB.",
                                     "EPUB ebooks", "application/epub+zip", 0.95);
                }
                if ("application/vnd.oasis.opendocument.text" == s_declared) {
                    return make_clue("odf-text", "OpenDocument text",
                                     "The ZIP container's mimetype entry says OpenDocument text.",
                                     "OpenDocument text files",
                                     "application/vnd.oasis.opendocument.text", 0.95);
                }
                if ("application/vnd.oasis.opendocument.spreadsheet" == s_declared) {
                    return make_clue(
                        "odf-spreadsheet", "OpenDocument spreadsheet",
                        "The ZIP container's mimetype entry says OpenDocument spreadsheet.",
                        "OpenDocument spreadsheets",
                        "application/vnd.oasis.opendocument.spreadsheet", 0.95);
                }
                if ("application/vnd.oasis.opendocument.presentation" == s_declared) {
                    return make_clue(
                        "odf-presentation", "OpenDocument presentation",
                        "The ZIP container's mimetype entry says OpenDocument presentation.",
                        "OpenDocument presentations",
                        "application/vnd.oasis.opendocument.presentation", 0.95);
                }
                if ("application/vnd.oasis.opendocument.graphics" == s_declared) {
                    return make_clue(
                        "odf-graphics", "OpenDocument drawing",
                        "The ZIP container's mimetype entry says OpenDocument drawing.",
                        "OpenDocument drawings",
                        "application/vnd.oasis.opendocument.graphics", 0.95);
                }
            }
        }
    }
    if (o_names.count("AndroidManifest.xml") > 0 && o_names.count("classes.dex") > 0) {
        return make_clue("apk", "Android package",
                         "The ZIP container holds AndroidManifest.xml and classes.dex.",
                         "Android packages", "application/vnd.android.package-archive", 0.95);
    }
    if (o_names.count("META-INF/MANIFEST.MF") > 0) {
        for (const std::string &s_name : o_names) {
            if (util::ends_with(s_name, ".class")) {
                return make_clue("jar", "Java archive",
                                 "The ZIP container holds a Java manifest and class files.",
                                 "Java archives", "application/java-archive", 0.9);
            }
        }
    }
    const bool b_has_content_types = o_names.count("[Content_Types].xml") > 0;
    if (b_has_content_types) {
        for (const std::string &s_name : o_names) {
            if (util::starts_with(s_name, "word/")) {
                return make_clue(
                    "word", "Word document",
                    "The ZIP container holds Microsoft Word document parts.",
                    "Word documents",
                    "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
                    0.93);
            }
            if (util::starts_with(s_name, "xl/")) {
                return make_clue(
                    "spreadsheet", "Excel workbook",
                    "The ZIP container holds Microsoft Excel workbook parts.",
                    "Excel workbooks",
                    "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet", 0.93);
            }
            if (util::starts_with(s_name, "ppt/")) {
                return make_clue(
                    "presentation", "PowerPoint presentation",
                    "The ZIP container holds Microsoft PowerPoint presentation parts.",
                    "PowerPoint presentations",
                    "application/vnd.openxmlformats-officedocument.presentationml.presentation",
                    0.93);
            }
        }
    }
    return {};
}

clue_o signature_clue(const std::string &s_header) {
    if (11 > s_header.size() || 0 != s_header.compare(0, 4, "\x7f" "ELF")) {
        return {};
    }
    if ("AI" == s_header.substr(8, 2) &&
        ("\x01" == s_header.substr(10, 1) || "\x02" == s_header.substr(10, 1))) {
        clue_o o_clue;
        o_clue.s_kind = "signature";
        o_clue.s_value = "appimage";
        o_clue.s_label = "AppImage bundle";
        o_clue.s_description = "The ELF header carries the AppImage signature bytes.";
        o_clue.s_match_label = "AppImage bundles";
        o_clue.s_mime = "application/vnd.appimage";
        o_clue.d_confidence = 0.96;
        return o_clue;
    }
    return {};
}

}  // namespace

std::string clue_o::token() const {
    return s_kind + ":" + s_value;
}

json::value_c clue_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("kind", json::value_c::make_string(s_kind));
    o_value.set_member("value", json::value_c::make_string(s_value));
    o_value.set_member("token", json::value_c::make_string(token()));
    o_value.set_member("label", json::value_c::make_string(s_label));
    o_value.set_member("description", json::value_c::make_string(s_description));
    o_value.set_member("match_label", json::value_c::make_string(s_match_label));
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("confidence",
                       json::value_c::make_number(std::round(d_confidence * 100.0) / 100.0));
    return o_value;
}

std::vector<clue_o> collect_clues(const std::string &s_path, const std::string &s_magic_mime,
                                  const std::string &s_extension_mime) {
    const std::string s_header = read_header(s_path);
    std::vector<clue_o> o_clues;
    const clue_o o_signature = signature_clue(s_header);
    if (!o_signature.s_kind.empty()) {
        o_clues.push_back(o_signature);
    }
    const clue_o o_container = container_clue(s_path, s_magic_mime);
    if (!o_container.s_kind.empty()) {
        o_clues.push_back(o_container);
    }
    const clue_o o_shebang = shebang_clue(s_path, s_header);
    if (!o_shebang.s_kind.empty()) {
        o_clues.push_back(o_shebang);
    }
    const clue_o o_filename = filename_clue(s_path, s_extension_mime);
    if (!o_filename.s_kind.empty()) {
        o_clues.push_back(o_filename);
    }
    return o_clues;
}

}  // namespace filetype::clues
