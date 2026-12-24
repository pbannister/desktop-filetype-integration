#include "identify/file_identifier.h"

#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace filetype::identify {

namespace {

std::set<std::string> template_mime_types() {
    return {"application/x-php", "text/x-php", "application/x-httpd-php", "text/x-eruby",
            "application/x-jsp", "application/x-aspx", "application/x-razor",
            "application/x-erb", "application/x-ejs", "application/x-handlebars",
            "application/x-mustache", "text/x-twig", "application/x-liquid",
            "application/x-nunjucks", "application/x-jinja2", "application/x-pug",
            "application/x-haml", "application/x-slim", "application/x-coldfusion",
            "application/x-vue", "application/x-svelte", "application/x-astro",
            "application/x-asp", "application/x-jsx", "application/x-tsx",
            "application/x-ssi"};
}

std::set<std::string> appimage_base_types() {
    return {"application/x-executable", "application/x-pie-executable",
            "application/x-sharedlib", "application/x-iso9660-image",
            "application/x-cd-image", "application/vnd.efi.iso"};
}

std::set<std::string> executable_bundle_types() {
    return {"application/vnd.appimage", "application/x-iso9660-appimage"};
}

std::set<std::string> template_body_types() {
    return {"text/html", "application/xhtml+xml", "text/plain", "application/xml",
            "text/xml", "application/javascript", "text/javascript",
            "application/x-javascript", "application/typescript", "text/typescript",
            "text/x-typescript"};
}

bool compatible(const std::string &s_magic_mime, const std::string &s_extension_mime,
                const mime::type_index_c &o_index) {
    const std::string s_magic_canonical = o_index.canonical(s_magic_mime);
    const std::string s_extension_canonical = o_index.canonical(s_extension_mime);
    if (s_magic_canonical == s_extension_canonical) {
        return true;
    }
    if (appimage_base_types().count(s_magic_canonical) > 0 &&
        executable_bundle_types().count(s_extension_canonical) > 0) {
        return true;
    }
    const std::vector<std::string> o_extension_family = o_index.family(s_extension_canonical);
    if (std::find(o_extension_family.begin(), o_extension_family.end(), s_magic_canonical) !=
        o_extension_family.end()) {
        return true;
    }
    const std::vector<std::string> o_magic_family = o_index.family(s_magic_canonical);
    return std::find(o_magic_family.begin(), o_magic_family.end(), s_extension_canonical) !=
           o_magic_family.end();
}

std::string run_file_tool(const std::vector<std::string> &o_arguments,
                          std::map<std::string, std::string> &o_unused,
                          std::string &s_error) {
    (void)o_unused;
    const std::string s_program = util::find_in_path("file");
    if (s_program.empty()) {
        s_error = "the file utility is not installed";
        return "";
    }
    std::vector<std::string> o_command = {s_program};
    o_command.insert(o_command.end(), o_arguments.begin(), o_arguments.end());
    std::map<std::string, std::string> o_environment;
    o_environment["LC_ALL"] = "C";
    const util::command_result_o o_result = util::run_command(o_command, o_environment, 30);
    if (!o_result.b_started) {
        s_error = o_result.s_error;
        return "";
    }
    if (0 != o_result.i_status) {
        const std::string s_message = util::trim(o_result.s_error.empty() ? o_result.s_output
                                                                          : o_result.s_error);
        s_error = s_message.empty()
                      ? "file exited " + std::to_string(o_result.i_status)
                      : s_message;
        return "";
    }
    if (o_result.b_output_truncated) {
        s_error = "the file utility output was too large";
        return "";
    }
    return util::trim(o_result.s_output);
}

bool is_mime_type(const std::string &s_value) {
    const std::size_t u_slash = s_value.find('/');
    return std::string::npos != u_slash && 0 < u_slash && u_slash + 1 < s_value.size() &&
           std::string::npos == s_value.find('/', u_slash + 1) &&
           std::string::npos == s_value.find_first_of(" \t\r\n:");
}

}  // namespace

bool magic_result_o::known() const {
    return !s_mime.empty() && !mime::is_generic_mime(s_mime);
}

json::value_c magic_result_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("encoding", json::value_c::make_string(s_encoding));
    o_value.set_member("description", json::value_c::make_string(s_description));
    o_value.set_member("available", json::value_c::make_boolean(b_available));
    o_value.set_member("error", json::value_c::make_string(s_error));
    return o_value;
}

bool extension_hint_o::known() const {
    return !s_mime.empty();
}

json::value_c extension_hint_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("suffix", json::value_c::make_string(s_suffix));
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("description", json::value_c::make_string(s_description));
    o_value.set_member("known", json::value_c::make_boolean(known()));
    json::value_c o_alternatives = json::value_c::make_array();
    for (std::size_t u_index = 1; u_index < o_matches.size(); ++u_index) {
        json::value_c o_alternative = json::value_c::make_object();
        o_alternative.set_member("mime", json::value_c::make_string(o_matches[u_index].s_mime));
        o_alternative.set_member("description",
                                 json::value_c::make_string(o_matches[u_index].s_description));
        o_alternative.set_member("pattern",
                                 json::value_c::make_string(o_matches[u_index].s_pattern));
        o_alternatives.append_item(o_alternative);
    }
    o_value.set_member("alternatives", o_alternatives);
    return o_value;
}

json::value_c conflict_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("content_mime", json::value_c::make_string(s_content_mime));
    o_value.set_member("name_mime", json::value_c::make_string(s_name_mime));
    o_value.set_member("resolution", json::value_c::make_string(s_resolution));
    o_value.set_member("explanation", json::value_c::make_string(s_explanation));
    return o_value;
}

std::string identification_o::name() const {
    const std::string s_name = util::basename(s_path);
    return s_name.empty() ? s_path : s_name;
}

std::string identification_o::confidence_label() const {
    if (0.9 <= d_confidence) {
        return "high";
    }
    if (0.7 <= d_confidence) {
        return "medium";
    }
    return "low";
}

json::value_c identification_o::to_json() const {
    json::value_c o_value = json::value_c::make_object();
    o_value.set_member("path", json::value_c::make_string(s_path));
    o_value.set_member("name", json::value_c::make_string(name()));
    o_value.set_member("exists", json::value_c::make_boolean(b_exists));
    o_value.set_member("is_directory", json::value_c::make_boolean(b_is_directory));
    o_value.set_member("is_symlink", json::value_c::make_boolean(b_is_symlink));
    o_value.set_member("is_regular", json::value_c::make_boolean(b_is_regular));
    o_value.set_member("size", json::value_c::make_int(i_size));
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("description", json::value_c::make_string(s_description));
    o_value.set_member("category", json::value_c::make_string(s_category));
    o_value.set_member("category_label", json::value_c::make_string(s_category_label));
    o_value.set_member("generic_icon", json::value_c::make_string(s_generic_icon));
    o_value.set_member("source", json::value_c::make_string(s_source));
    o_value.set_member("confidence",
                       json::value_c::make_number(std::round(d_confidence * 100.0) / 100.0));
    o_value.set_member("confidence_label", json::value_c::make_string(confidence_label()));
    o_value.set_member("magic", o_magic.to_json());
    o_value.set_member("extension", o_extension.to_json());
    json::value_c o_clues_value = json::value_c::make_array();
    for (const clues::clue_o &o_clue : o_clues) {
        o_clues_value.append_item(o_clue.to_json());
    }
    o_value.set_member("clues", o_clues_value);
    o_value.set_member("conflict", b_has_conflict ? o_conflict.to_json()
                                                  : json::value_c::make_null());
    json::value_c o_reasons_value = json::value_c::make_array();
    for (const std::string &s_reason : o_reasons) {
        o_reasons_value.append_item(json::value_c::make_string(s_reason));
    }
    o_value.set_member("reasons", o_reasons_value);
    return o_value;
}

magic_result_o magic_probe(const std::string &s_path, bool b_want_description) {
    magic_result_o o_result;
    o_result.b_available = util::command_exists("file");
    struct stat o_status;
    errno = 0;
    if (0 != ::stat(s_path.c_str(), &o_status)) {
        o_result.s_error = (EACCES == errno || EPERM == errno) ? "permission denied"
                                                               : "path does not exist";
        return o_result;
    }
    if (S_ISREG(o_status.st_mode) && 0 != ::access(s_path.c_str(), R_OK)) {
        o_result.s_error = (EACCES == errno || EPERM == errno) ? "permission denied"
                                                               : "the file cannot be read";
        return o_result;
    }
    std::map<std::string, std::string> o_unused;
    std::string s_error;
    const std::string s_output =
        run_file_tool({"--brief", "--mime-type", "--mime-encoding", "--", s_path}, o_unused,
                      s_error);
    if (!s_error.empty()) {
        o_result.s_error = s_error;
        return o_result;
    }
    for (const std::string &s_raw : util::split(s_output, ';')) {
        const std::string s_part = util::trim(s_raw);
        if (util::starts_with(s_part, "charset=")) {
            o_result.s_encoding = util::trim(s_part.substr(8));
        } else if (!s_part.empty() && o_result.s_mime.empty()) {
            o_result.s_mime = mime::normalize_mime(s_part);
        }
    }
    if (!o_result.s_mime.empty() && !is_mime_type(o_result.s_mime)) {
        o_result.s_mime.clear();
        o_result.s_encoding.clear();
        o_result.s_error = s_output;
        return o_result;
    }
    if (b_want_description) {
        std::string s_description_error;
        o_result.s_description =
            run_file_tool({"--brief", "--", s_path}, o_unused, s_description_error);
        if (!s_description_error.empty()) {
            o_result.s_description.clear();
        }
    }
    return o_result;
}

extension_hint_o extension_hint(const std::string &s_path, const mime::type_index_c &o_index) {
    extension_hint_o o_hint;
    const std::string s_basename = util::basename(s_path);
    if (s_basename.empty()) {
        return o_hint;
    }
    const std::vector<mime::glob_match_o> o_matches = o_index.lookup_extension(s_basename);
    if (!o_matches.empty()) {
        o_hint.s_suffix = o_matches[0].s_extension;
        o_hint.s_mime = o_matches[0].s_mime;
        o_hint.s_description = o_matches[0].s_description;
        o_hint.o_matches = o_matches;
        return o_hint;
    }
    std::string s_suffix = util::extension_lower(s_basename);
    if (!s_basename.empty() && '.' == s_basename[0] &&
        1 == std::count(s_basename.begin(), s_basename.end(), '.')) {
        s_suffix.clear();
    }
    o_hint.s_suffix = s_suffix;
    return o_hint;
}

identification_o identify(const std::string &s_path, const mime::type_index_c &o_index,
                          bool b_want_description) {
    identification_o o_id;
    const std::string s_target = util::expand_user(s_path);
    o_id.s_path = s_target;
    struct stat o_lstat;
    errno = 0;
    const bool b_exists = 0 == ::lstat(s_target.c_str(), &o_lstat);
    const int i_lstat_error = b_exists ? 0 : errno;
    bool b_is_symlink = false;
    bool b_broken_symlink = false;
    bool b_is_directory = false;
    bool b_is_regular = false;
    long long i_size = 0;
    mode_t u_mode = 0;
    if (b_exists) {
        b_is_symlink = S_ISLNK(o_lstat.st_mode);
        struct stat o_stat;
        struct stat o_followed;
        if (0 == ::stat(s_target.c_str(), &o_stat)) {
            o_followed = o_stat;
        } else {
            o_followed = o_lstat;
            if (b_is_symlink) {
                b_broken_symlink = true;
            }
        }
        b_is_directory = S_ISDIR(o_followed.st_mode);
        b_is_regular = S_ISREG(o_followed.st_mode);
        u_mode = o_followed.st_mode;
        i_size = static_cast<long long>(o_followed.st_size);
    }
    if (!b_exists) {
        const bool b_denied = (EACCES == i_lstat_error || EPERM == i_lstat_error);
        o_id.s_mime = "application/x-missing-file";
        o_id.s_description = b_denied ? "Inaccessible file" : "Missing file";
        o_id.s_category = "unknown";
        o_id.s_category_label = mime::category_label("unknown");
        o_id.s_source = "filesystem";
        o_id.d_confidence = 1.0;
        o_id.o_magic.s_error = b_denied ? "permission denied" : "path does not exist";
        o_id.b_exists = false;
        o_id.s_generic_icon = "text-x-generic";
        o_id.o_reasons.push_back(
            b_denied ? "The path cannot be accessed: permission denied."
                     : "The path does not exist on this machine.");
        return o_id;
    }
    if (b_broken_symlink) {
        o_id.s_mime = "inode/symlink";
        o_id.s_description = o_index.description("inode/symlink");
        o_id.s_category = "link";
        o_id.s_category_label = mime::category_label("link");
        o_id.s_source = "filesystem";
        o_id.d_confidence = 1.0;
        o_id.o_magic.s_mime = "inode/symlink";
        o_id.o_magic.s_description = "broken symbolic link";
        o_id.o_magic.s_error = "target does not exist";
        o_id.b_is_symlink = true;
        o_id.i_size = i_size;
        o_id.s_generic_icon = "emblem-symbolic-link";
        o_id.o_reasons.push_back(
            "The path is a broken symbolic link; its target does not exist.");
        return o_id;
    }
    if (b_is_directory) {
        o_id.s_mime = "inode/directory";
        o_id.s_description = o_index.description("inode/directory");
        o_id.s_category = "directory";
        o_id.s_category_label = mime::category_label("directory");
        o_id.s_source = "filesystem";
        o_id.d_confidence = 1.0;
        o_id.o_magic.s_mime = "inode/directory";
        o_id.o_magic.s_description = "directory";
        o_id.b_is_directory = true;
        o_id.b_is_symlink = b_is_symlink;
        o_id.i_size = i_size;
        o_id.s_generic_icon = "folder";
        o_id.o_reasons.push_back("The path is a directory, not a file.");
        return o_id;
    }
    if (!b_is_regular) {
        std::string s_mime = "inode/unknown";
        if (S_ISFIFO(u_mode)) {
            s_mime = "inode/fifo";
        } else if (S_ISSOCK(u_mode)) {
            s_mime = "inode/socket";
        } else if (S_ISCHR(u_mode)) {
            s_mime = "inode/chardevice";
        } else if (S_ISBLK(u_mode)) {
            s_mime = "inode/blockdevice";
        }
        o_id.s_mime = o_index.canonical(s_mime);
        o_id.s_description = o_index.description(o_id.s_mime);
        o_id.s_category = o_index.category(o_id.s_mime);
        o_id.s_category_label = mime::category_label(o_id.s_category);
        o_id.s_source = "filesystem";
        o_id.d_confidence = 1.0;
        o_id.o_magic.s_mime = o_id.s_mime;
        o_id.o_magic.s_error = "not a regular file";
        o_id.b_is_symlink = b_is_symlink;
        o_id.b_is_regular = false;
        o_id.i_size = i_size;
        o_id.s_generic_icon = o_index.generic_icon(o_id.s_mime);
        o_id.o_reasons.push_back("The path is a special file, not a regular file.");
        return o_id;
    }
    extension_hint_o o_hint = extension_hint(s_target, o_index);
    const magic_result_o o_magic = magic_probe(s_target, b_want_description);
    const std::set<std::string> tsx_body_types = {
        "text/html", "application/xhtml+xml", "text/plain", "application/javascript",
        "text/javascript", "application/x-javascript", "application/typescript",
        "text/typescript", "text/x-typescript"};
    if ("tsx" == o_hint.s_suffix &&
        ("application/x-tiled-tsx" == o_hint.s_mime || o_hint.s_mime.empty()) &&
        tsx_body_types.count(o_magic.s_mime) > 0) {
        o_hint.s_mime = "application/x-tsx";
        o_hint.s_description = "React TSX source";
    }
    const std::vector<clues::clue_o> o_clues = clues::collect_clues(s_target, o_magic.s_mime,
                                                                   o_hint.s_mime);
    std::vector<std::string> o_reasons;
    if (!o_magic.s_mime.empty()) {
        std::string s_reason = "libmagic reports " + o_magic.s_mime;
        if (!o_magic.s_encoding.empty()) {
            s_reason += " (" + o_magic.s_encoding + ")";
        }
        s_reason += ".";
        o_reasons.push_back(s_reason);
    } else if (!o_magic.s_error.empty()) {
        o_reasons.push_back("libmagic could not answer: " + o_magic.s_error + ".");
    }
    if (!o_hint.s_mime.empty()) {
        o_reasons.push_back(
            o_hint.s_suffix.empty()
                ? "The name " + util::basename(s_target) + " means " + o_hint.s_mime + "."
                : "The name ends in ." + o_hint.s_suffix + ", which means " + o_hint.s_mime +
                      ".");
    }
    for (const clues::clue_o &o_clue : o_clues) {
        o_reasons.push_back(o_clue.s_description);
    }
    std::string s_chosen;
    std::string s_source = "fallback";
    double d_confidence = 0.3;
    bool b_has_conflict = false;
    conflict_o o_conflict;
    const clues::clue_o *p_signature_appimage = nullptr;
    const clues::clue_o *p_structural = nullptr;
    for (const clues::clue_o &o_clue : o_clues) {
        if ("signature" == o_clue.s_kind && "appimage" == o_clue.s_value) {
            p_signature_appimage = &o_clue;
        }
        if ((nullptr == p_structural) &&
            ("container" == o_clue.s_kind || "shebang" == o_clue.s_kind) &&
            !o_clue.s_mime.empty()) {
            p_structural = &o_clue;
        }
    }
    const bool b_magic_specific =
        !o_magic.s_mime.empty() && !mime::is_generic_mime(o_magic.s_mime);
    const std::set<std::string> o_templates = template_mime_types();
    const std::set<std::string> o_bodies = template_body_types();
    if (nullptr != p_signature_appimage &&
        appimage_base_types().count(o_magic.s_mime) > 0) {
        s_chosen = p_signature_appimage->s_mime;
        s_source = "content";
        d_confidence = p_signature_appimage->d_confidence;
        o_reasons.push_back("The signature bytes identify an AppImage bundle.");
    } else if (nullptr != p_structural && mime::is_generic_mime(o_magic.s_mime) &&
               (o_hint.s_mime.empty() || mime::is_generic_mime(o_hint.s_mime)) &&
               ("shebang" != p_structural->s_kind ||
                o_index.types().count(p_structural->s_mime) > 0)) {
        s_chosen = p_structural->s_mime;
        s_source = "content";
        d_confidence = p_structural->d_confidence;
        const std::string s_label_lower = util::to_lower(p_structural->s_label);
        o_reasons.push_back("The " + s_label_lower +
                            " clue supplies the type because the bytes and the name are generic.");
    } else if (b_magic_specific && !o_hint.s_mime.empty()) {
        if (o_templates.count(o_hint.s_mime) > 0 && o_bodies.count(o_magic.s_mime) > 0) {
            s_chosen = o_hint.s_mime;
            s_source = "name";
            d_confidence = 0.92;
            o_reasons.push_back("The name says " + o_index.description(o_hint.s_mime) +
                                "; the " + o_magic.s_mime +
                                " body is the template content, not the file type.");
        } else if (compatible(o_magic.s_mime, o_hint.s_mime, o_index)) {
            s_chosen = o_hint.s_mime;
            s_source = "agreement";
            d_confidence = 0.97;
            o_reasons.push_back(
                "The bytes and the name agree; the name is the more specific type.");
        } else {
            s_chosen = o_magic.s_mime;
            s_source = "content";
            d_confidence = 0.82;
            b_has_conflict = true;
            o_conflict.s_content_mime = o_magic.s_mime;
            o_conflict.s_name_mime = o_hint.s_mime;
            o_conflict.s_resolution = "content";
            o_conflict.s_explanation =
                "The bytes look like " + o_index.description(o_magic.s_mime) +
                " but the name suggests " + o_index.description(o_hint.s_mime) +
                ". The bytes win; the file may have been renamed.";
            o_reasons.push_back(o_conflict.s_explanation);
        }
    } else if (b_magic_specific) {
        s_chosen = o_magic.s_mime;
        s_source = "content";
        d_confidence = 0.95;
        o_reasons.push_back("No known extension; the content identifies the type.");
    } else if (!o_hint.s_mime.empty()) {
        s_chosen = o_hint.s_mime;
        s_source = "name";
        d_confidence = !o_magic.s_mime.empty() ? 0.8 : 0.68;
        if (!o_magic.s_mime.empty() && mime::is_generic_mime(o_magic.s_mime)) {
            o_reasons.push_back("The bytes are only " + o_magic.s_mime +
                                ", so the extension supplies the type.");
        } else {
            o_reasons.push_back(
                "The extension supplies the type because libmagic could not answer.");
        }
    } else if (!o_magic.s_mime.empty()) {
        s_chosen = o_magic.s_mime;
        s_source = "content";
        d_confidence = 0.35;
        o_reasons.push_back("Only a generic content type was found and the name is not known.");
    } else {
        s_chosen = "application/octet-stream";
        s_source = "fallback";
        d_confidence = 0.2;
        o_reasons.push_back("Neither the bytes nor the name identify this file.");
    }
    s_chosen = o_index.canonical(s_chosen);
    o_id.s_mime = s_chosen;
    o_id.s_description = o_index.description(s_chosen);
    o_id.s_category = o_index.category(s_chosen);
    o_id.s_category_label = mime::category_label(o_id.s_category);
    o_id.s_source = s_source;
    o_id.d_confidence = d_confidence;
    o_id.o_magic = o_magic;
    o_id.o_extension = o_hint;
    o_id.b_has_conflict = b_has_conflict;
    o_id.o_conflict = o_conflict;
    o_id.o_reasons = o_reasons;
    o_id.o_clues = o_clues;
    o_id.b_is_symlink = b_is_symlink;
    o_id.b_is_regular = b_is_regular;
    o_id.i_size = i_size;
    o_id.s_generic_icon = o_index.generic_icon(s_chosen);
    return o_id;
}

}  // namespace filetype::identify
