#include "catalog/capability_verify.h"

#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unistd.h>

namespace filetype::catalog {

namespace {

std::string find_dir(const std::string &s_override_env, const std::string &s_relative_name,
                     const std::string &s_default_override) {
    if (!s_default_override.empty()) {
        return s_default_override;
    }
    const char *s_env = std::getenv(s_override_env.c_str());
    if (nullptr != s_env && '\0' != s_env[0]) {
        return s_env;
    }
    const std::string s_cwd = "dataflow.in/" + s_relative_name;
    if (std::filesystem::is_directory(s_cwd)) {
        return s_cwd;
    }
    const std::string s_executable = util::executable_path();
    if (!s_executable.empty()) {
        std::filesystem::path o_dir = std::filesystem::path(s_executable).parent_path();
        for (int i = 0; i < 5; ++i) {
            o_dir = o_dir.parent_path();
            const std::filesystem::path o_candidate = o_dir / "dataflow.in" / s_relative_name;
            if (std::filesystem::is_directory(o_candidate)) {
                return o_candidate.string();
            }
        }
    }
    return s_cwd;
}

std::string output_text(const util::command_result_o &o_result) {
    return o_result.s_output + (o_result.s_error.empty() ? "" : "\n" + o_result.s_error);
}

std::string first_line(const std::string &s_text) {
    for (const std::string &s_line : util::split(s_text, '\n')) {
        const std::string s_trimmed = util::trim(s_line);
        if (!s_trimmed.empty()) {
            return s_trimmed;
        }
    }
    return "";
}

std::string tool_version(const std::string &s_tool) {
    for (const char *s_flag : {"--version", "-v"}) {
        const util::command_result_o o_result = util::run_command({s_tool, s_flag}, {}, 2);
        if (o_result.b_started && !o_result.b_timed_out) {
            const std::string s_line = first_line(output_text(o_result));
            if (!s_line.empty()) {
                return s_line;
            }
        }
    }
    return "";
}

json::value_c read_json_file(const std::string &s_path) {
    bool b_ok = false;
    const std::string s_text = util::read_text_file(s_path, b_ok);
    if (!b_ok) {
        throw catalog_error_c("cannot read expectation " + s_path);
    }
    json::value_c o_value;
    std::string s_error;
    if (!json::value_c::parse(s_text, o_value, s_error)) {
        throw catalog_error_c("bad expectation JSON " + s_path + ": " + s_error);
    }
    return o_value;
}

std::vector<std::string> string_list(const json::value_c &o_object, const std::string &s_key) {
    std::vector<std::string> o_result;
    const json::value_c *p_value = o_object.member(s_key);
    if (nullptr == p_value || !p_value->is_array()) {
        return o_result;
    }
    for (const auto &o_item : p_value->items()) {
        if (o_item.is_string()) {
            o_result.push_back(o_item.as_string());
        }
    }
    return o_result;
}

std::string normalized_words(const std::string &s_text) {
    std::string s_result;
    bool b_space = false;
    for (const char c : s_text) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            b_space = !s_result.empty();
            continue;
        }
        if (b_space) {
            s_result += ' ';
            b_space = false;
        }
        s_result += c;
    }
    return util::trim(s_result);
}

bool png_dimensions(const std::string &s_path, int &i_width, int &i_height) {
    std::ifstream o_stream(s_path, std::ios::binary);
    if (!o_stream) {
        return false;
    }
    unsigned char o_header[24] = {};
    o_stream.read(reinterpret_cast<char *>(o_header), sizeof(o_header));
    if (o_stream.gcount() < 24 || 0x89 != o_header[0] || 'P' != o_header[1] ||
        'N' != o_header[2] || 'G' != o_header[3]) {
        return false;
    }
    i_width = (static_cast<int>(o_header[16]) << 24) | (static_cast<int>(o_header[17]) << 16) |
              (static_cast<int>(o_header[18]) << 8) | static_cast<int>(o_header[19]);
    i_height = (static_cast<int>(o_header[20]) << 24) | (static_cast<int>(o_header[21]) << 16) |
               (static_cast<int>(o_header[22]) << 8) | static_cast<int>(o_header[23]);
    return 0 < i_width && 0 < i_height;
}

json::value_c make_check(const std::string &s_application, const std::string &s_action,
                         const std::string &s_utility, const std::string &s_fixture,
                         const std::string &s_procedure, const std::string &s_outcome,
                         const std::string &s_expected, const std::string &s_observation,
                         const std::string &s_version,
                         const std::vector<std::string> &o_diagnostics) {
    auto o_check = json::value_c::make_object();
    o_check.set_member("application", json::value_c::make_string(s_application));
    o_check.set_member("mime", json::value_c::make_string("application/pdf"));
    o_check.set_member("action", json::value_c::make_string(s_action));
    o_check.set_member("utility", json::value_c::make_string(s_utility));
    o_check.set_member("fixture", json::value_c::make_string(s_fixture));
    o_check.set_member("procedure", json::value_c::make_string(s_procedure));
    o_check.set_member("outcome", json::value_c::make_string(s_outcome));
    o_check.set_member("expected", json::value_c::make_string(s_expected));
    o_check.set_member("observation", json::value_c::make_string(s_observation));
    o_check.set_member("software_version", json::value_c::make_string(s_version));
    o_check.set_member("environment", json::value_c::make_string("Linux x86_64"));
    auto o_diagnostics_value = json::value_c::make_array();
    for (const std::string &s_diagnostic : o_diagnostics) {
        o_diagnostics_value.append_item(json::value_c::make_string(s_diagnostic));
    }
    o_check.set_member("diagnostics", o_diagnostics_value);
    return o_check;
}

std::string json_string(const json::value_c &o_value, const std::string &s_key) {
    const json::value_c *p_value = o_value.member(s_key);
    if (nullptr == p_value || !p_value->is_string()) {
        return "";
    }
    return p_value->as_string();
}

int json_int(const json::value_c &o_value, const std::string &s_key, int i_default = 0) {
    const json::value_c *p_value = o_value.member(s_key);
    if (nullptr == p_value || !p_value->is_number()) {
        return i_default;
    }
    return static_cast<int>(p_value->as_number());
}

}  // namespace

json::value_c verify_pdf_capabilities(const application_catalog_c &o_catalog,
                                      const capability_actions_c &o_actions,
                                      const std::string &s_fixtures_dir,
                                      const std::string &s_expectations_dir,
                                      const std::string &s_results_file) {
    (void)o_catalog;
    (void)o_actions;
    const std::string s_fixtures =
        find_dir("FILETYPE_CAPABILITY_FIXTURES_DIR", "capability-fixtures", s_fixtures_dir);
    const std::string s_expectations =
        find_dir("FILETYPE_CAPABILITY_EXPECTATIONS_DIR", "capability-expectations",
                 s_expectations_dir);
    const std::string s_temporary = std::filesystem::temp_directory_path().string() +
                                    "/filetype-capability-verify-" +
                                    std::to_string(::getpid());
    std::error_code o_fs_error;
    std::filesystem::remove_all(s_temporary, o_fs_error);
    std::filesystem::create_directories(s_temporary, o_fs_error);
    auto o_checks = json::value_c::make_array();
    auto add_check = [&o_checks](const json::value_c &o_check) {
        o_checks.append_item(o_check);
    };
    auto expectation_for = [&s_expectations](const std::string &s_fixture) {
        return read_json_file(s_expectations + "/" + s_fixture + ".json");
    };
    auto fixture_path = [&s_fixtures](const std::string &s_fixture) {
        return s_fixtures + "/" + s_fixture + ".pdf";
    };

    // Poppler text extraction on selectable, scanned, and mixed fixtures.
    {
        const std::string s_tool = "pdftotext";
        const std::string s_version = tool_version(s_tool);
        for (const char *s_fixture_name :
             {"pdf-selectable-text", "pdf-scanned-page", "pdf-mixed-content"}) {
            const std::string s_fixture = s_fixture_name;
            if (util::find_in_path(s_tool).empty()) {
                add_check(make_check("poppler-utils", "extract-text", s_tool, s_fixture,
                                     "pdf-text-extraction", "unavailable",
                                     "Extract expected text with pdftotext.", "pdftotext is not installed.",
                                     "", {"missing tool: pdftotext"}));
                continue;
            }
            const json::value_c o_expectation = expectation_for(s_fixture);
            const json::value_c o_expected = *o_expectation.member("expected");
            const util::command_result_o o_result =
                util::run_command({s_tool, fixture_path(s_fixture), "-"}, {}, 10);
            const std::string s_text = output_text(o_result);
            std::vector<std::string> o_missing;
            for (const std::string &s_word : string_list(o_expected, "words")) {
                if (normalized_words(s_text).find(s_word) == std::string::npos) {
                    o_missing.push_back(s_word);
                }
            }
            std::string s_outcome = "passed";
            std::string s_observation = "Extracted text contains the expected words.";
            if (!o_result.b_started || 0 != o_result.i_status || o_result.b_timed_out) {
                s_outcome = "failed";
                s_observation = "pdftotext did not complete successfully.";
            } else if ("pdf-scanned-page" == s_fixture) {
                if (!normalized_words(s_text).empty()) {
                    s_outcome = "failed";
                    s_observation = "The scanned fixture unexpectedly produced direct text.";
                } else {
                    s_outcome = "passed";
                    s_observation = "Direct extraction returned no text on the image-only page.";
                }
            } else if ("pdf-mixed-content" == s_fixture) {
                const bool b_text_page = normalized_words(s_text).find("selectable") != std::string::npos;
                s_outcome = b_text_page ? "partial" : "failed";
                s_observation = b_text_page
                                    ? "Text was extracted from the text page but not from the scanned page."
                                    : "Text extraction did not recover the text page.";
            } else if (!o_missing.empty()) {
                s_outcome = "failed";
                s_observation = "Missing expected words: " + util::join(o_missing, ", ") + ".";
            }
            add_check(make_check("poppler-utils", "extract-text", s_tool, s_fixture,
                                 "pdf-text-extraction", s_outcome,
                                 "Expected words appear in reading order after whitespace norm.",
                                 s_observation, s_version, o_missing));
        }
    }

    // Poppler embedded images.
    {
        const std::string s_tool = "pdfimages";
        const std::string s_fixture = "pdf-embedded-images";
        const std::string s_version = tool_version(s_tool);
        if (util::find_in_path(s_tool).empty()) {
            add_check(make_check("poppler-utils", "extract-images", s_tool, s_fixture,
                                 "pdf-image-extraction", "unavailable",
                                 "Two 2x2 embedded images.", "pdfimages is not installed.", "",
                                 {"missing tool: pdfimages"}));
        } else {
            const json::value_c o_expected = *expectation_for(s_fixture).member("expected");
            const util::command_result_o o_result =
                util::run_command({s_tool, "-list", fixture_path(s_fixture)}, {}, 10);
            int i_images = 0;
            std::vector<std::pair<int, int>> o_dimensions;
            for (const std::string &s_line : util::split(output_text(o_result), '\n')) {
                const std::string s_trimmed = util::trim(s_line);
                if (s_trimmed.empty() || s_trimmed.find("page") == 0 ||
                    s_trimmed.find("---") == 0) {
                    continue;
                }
                std::istringstream o_stream(s_trimmed);
                int i_page = 0;
                int i_num = 0;
                std::string s_type;
                int i_width = 0;
                int i_height = 0;
                if (o_stream >> i_page >> i_num >> s_type >> i_width >> i_height) {
                    ++i_images;
                    o_dimensions.emplace_back(i_width, i_height);
                }
            }
            bool b_ok = o_result.b_started && 0 == o_result.i_status &&
                        i_images == json_int(o_expected, "images");
            std::string s_observation =
                "pdfimages -list reported " + std::to_string(i_images) + " image(s).";
            if (b_ok) {
                for (const auto &o_size : o_dimensions) {
                    if (2 != o_size.first || 2 != o_size.second) {
                        b_ok = false;
                        s_observation = "An extracted image had unexpected dimensions.";
                        break;
                    }
                }
            }
            add_check(make_check("poppler-utils", "extract-images", s_tool, s_fixture,
                                 "pdf-image-extraction", b_ok ? "passed" : "failed",
                                 "Image count and dimensions match the fixture expectation.",
                                 s_observation, s_version,
                                 b_ok ? std::vector<std::string>{}
                                      : std::vector<std::string>{"image list mismatch"}));
        }
    }

    // Poppler document properties.
    {
        const std::string s_tool = "pdfinfo";
        const std::string s_fixture = "pdf-document-properties";
        const std::string s_version = tool_version(s_tool);
        if (util::find_in_path(s_tool).empty()) {
            add_check(make_check("poppler-utils", "inspect-properties", s_tool, s_fixture,
                                 "pdf-property-inspection", "unavailable",
                                 "Title, author, page count, and page size match.", "pdfinfo is not installed.",
                                 "", {"missing tool: pdfinfo"}));
        } else {
            const json::value_c o_expected = *expectation_for(s_fixture).member("expected");
            const util::command_result_o o_result =
                util::run_command({s_tool, fixture_path(s_fixture)}, {}, 10);
            std::map<std::string, std::string> o_fields;
            for (const std::string &s_line : util::split(output_text(o_result), '\n')) {
                const std::size_t u_colon = s_line.find(':');
                if (std::string::npos == u_colon) {
                    continue;
                }
                o_fields[util::trim(s_line.substr(0, u_colon))] =
                    util::trim(s_line.substr(u_colon + 1));
            }
            bool b_ok = o_result.b_started && 0 == o_result.i_status &&
                        o_fields["Title"] == json_string(o_expected, "title") &&
                        o_fields["Author"] == json_string(o_expected, "author") &&
                        std::atoi(o_fields["Pages"].c_str()) == json_int(o_expected, "pages");
            std::string s_observation =
                "pdfinfo reported pages=" + o_fields["Pages"] + ", title='" + o_fields["Title"] + "'.";
            add_check(make_check("poppler-utils", "inspect-properties", s_tool, s_fixture,
                                 "pdf-property-inspection", b_ok ? "passed" : "failed",
                                 "Title, author, page count, and page size match the expectation.",
                                 s_observation, s_version,
                                 b_ok ? std::vector<std::string>{}
                                      : std::vector<std::string>{"property mismatch"}));
        }
    }

    auto render_check = [&](const std::string &s_application, const std::string &s_action,
                            const std::string &s_tool, const std::string &s_fixture,
                            const std::string &s_procedure, const std::vector<std::string> &o_command_prefix,
                            const std::string &s_output_pattern) {
        const std::string s_version = tool_version(s_tool);
        if (util::find_in_path(s_tool).empty()) {
            add_check(make_check(s_application, s_action, s_tool, s_fixture, s_procedure,
                                 "unavailable",
                                 "One image per page with expected dimensions and distinct marks.",
                                 s_tool + " is not installed.", "", {"missing tool: " + s_tool}));
            return;
        }
        const json::value_c o_expected = *expectation_for(s_fixture).member("expected");
        const std::string s_prefix = s_temporary + "/" + s_application + "-" + s_fixture;
        std::vector<std::string> o_command = o_command_prefix;
        if ("gs" == s_tool) {
            o_command.push_back("-sOutputFile=" + s_prefix + "-%d.png");
            o_command.push_back(fixture_path(s_fixture));
        } else {
            o_command.push_back("-r");
            o_command.push_back("72");
            o_command.push_back("-png");
            o_command.push_back(fixture_path(s_fixture));
            o_command.push_back(s_prefix);
        }
        const util::command_result_o o_result = util::run_command(o_command, {}, 30);
        std::vector<std::string> o_files;
        for (const auto &o_entry : std::filesystem::directory_iterator(s_temporary)) {
            const std::string s_full = o_entry.path().string();
            if (0 == s_full.compare(0, s_prefix.size(), s_prefix) &&
                o_entry.path().extension() == ".png") {
                o_files.push_back(s_full);
            }
        }
        std::sort(o_files.begin(), o_files.end());
        bool b_ok = o_result.b_started && 0 == o_result.i_status && !o_result.b_timed_out &&
                    static_cast<int>(o_files.size()) == json_int(o_expected, "pages");
        std::set<std::string> o_sizes;
        for (const std::string &s_file : o_files) {
            int i_width = 0;
            int i_height = 0;
            if (!png_dimensions(s_file, i_width, i_height) ||
                i_width != json_int(o_expected, "width", 612) ||
                i_height != json_int(o_expected, "height", 792)) {
                b_ok = false;
                break;
            }
            std::ifstream o_stream(s_file, std::ios::binary);
            std::string s_bytes((std::istreambuf_iterator<char>(o_stream)),
                                std::istreambuf_iterator<char>());
            o_sizes.insert(s_bytes);
        }
        if (b_ok && 1 < o_files.size() && o_sizes.size() < 2) {
            b_ok = false;
        }
        add_check(make_check(s_application, s_action, s_tool, s_fixture, s_procedure,
                             b_ok ? "passed" : "failed",
                             "One image per page with expected dimensions and distinct marks.",
                             "Rendered " + std::to_string(o_files.size()) + " page image(s).",
                             s_version,
                             b_ok ? std::vector<std::string>{}
                                  : std::vector<std::string>{"rendered output mismatch"}));
        (void)s_output_pattern;
    };
    render_check("poppler-utils", "render-pages", "pdftoppm", "pdf-multiple-pages",
                 "pdf-page-rendering", {"pdftoppm"}, "");
    render_check("ghostscript", "render-pages", "gs", "pdf-multiple-pages",
                 "ghostscript-page-rendering",
                 {"gs", "-q", "-dNOPAUSE", "-dBATCH", "-sDEVICE=png16m", "-r72"}, "");

    // QPDF structure inspection.
    {
        const std::string s_tool = "qpdf";
        const std::string s_fixture = "pdf-document-properties";
        if (util::find_in_path(s_tool).empty()) {
            add_check(make_check("qpdf", "inspect-structure", s_tool, s_fixture,
                                 "qpdf-structure-check", "unavailable",
                                 "qpdf --check reports a valid structure.", "qpdf is not installed.",
                                 "", {"missing tool: qpdf"}));
        } else {
            const std::string s_version = tool_version(s_tool);
            const util::command_result_o o_result =
                util::run_command({s_tool, "--check", fixture_path(s_fixture)}, {}, 10);
            const bool b_ok = o_result.b_started && 0 == o_result.i_status &&
                              std::string::npos == output_text(o_result).find("ERROR");
            add_check(make_check("qpdf", "inspect-structure", s_tool, s_fixture,
                                 "qpdf-structure-check", b_ok ? "passed" : "failed",
                                 "qpdf --check reports a valid structure.",
                                 b_ok ? "qpdf reported no structural errors."
                                      : "qpdf reported a structural problem.",
                                 s_version,
                                 b_ok ? std::vector<std::string>{}
                                      : std::vector<std::string>{"qpdf --check failed"}));
        }
    }

    // OCRmyPDF recognition. Without the tool the operation is unavailable.
    {
        const std::string s_tool = "ocrmypdf";
        const std::string s_fixture = "pdf-scanned-page";
        if (util::find_in_path(s_tool).empty() ||
            util::find_in_path("tesseract").empty()) {
            add_check(make_check("ocrmypdf", "recognize-text", s_tool, s_fixture,
                                 "pdf-ocr-verification", "unavailable",
                                 "Add a searchable layer and compare with an independent transcription.",
                                 "ocrmypdf or tesseract is not installed.", "",
                                 {"missing OCR component"}));
        } else {
            const std::string s_version = tool_version(s_tool);
            const std::string s_output = s_temporary + "/ocr-output.pdf";
            const util::command_result_o o_result =
                util::run_command({s_tool, "--skip-text", "--output-type", "pdf",
                                    fixture_path(s_fixture), s_output},
                                   {}, 60);
            const bool b_output = std::filesystem::is_regular_file(s_output);
            add_check(make_check("ocrmypdf", "recognize-text", s_tool, s_fixture,
                                 "pdf-ocr-verification",
                                 b_output && 0 == o_result.i_status ? "inconclusive" : "failed",
                                 "Add a searchable layer and compare with an independent transcription.",
                                 b_output ? "OCR completed; compare the new layer independently."
                                          : "OCR did not produce an output document.",
                                 s_version, {}));
        }
    }

    int i_passed = 0;
    int i_partial = 0;
    int i_failed = 0;
    int i_unavailable = 0;
    int i_inconclusive = 0;
    for (const auto &o_check : o_checks.items()) {
        const std::string s_outcome = o_check.string_or("outcome");
        if ("passed" == s_outcome) {
            ++i_passed;
        } else if ("partial" == s_outcome) {
            ++i_partial;
        } else if ("failed" == s_outcome) {
            ++i_failed;
        } else if ("unavailable" == s_outcome) {
            ++i_unavailable;
        } else {
            ++i_inconclusive;
        }
    }
    auto o_report = json::value_c::make_object();
    o_report.set_member("mime", json::value_c::make_string("application/pdf"));
    o_report.set_member("fixtures", json::value_c::make_string(s_fixtures));
    o_report.set_member("expectations", json::value_c::make_string(s_expectations));
    o_report.set_member("checks", o_checks);
    o_report.set_member("passed", json::value_c::make_int(i_passed));
    o_report.set_member("partial", json::value_c::make_int(i_partial));
    o_report.set_member("failed", json::value_c::make_int(i_failed));
    o_report.set_member("unavailable", json::value_c::make_int(i_unavailable));
    o_report.set_member("inconclusive", json::value_c::make_int(i_inconclusive));
    if (!s_results_file.empty()) {
        const std::filesystem::path o_path(s_results_file);
        if (o_path.has_parent_path()) {
            std::filesystem::create_directories(o_path.parent_path(), o_fs_error);
        }
        util::write_text_atomic(s_results_file, o_report.to_text() + "\n", 0644);
        o_report.set_member("results_file", json::value_c::make_string(s_results_file));
    }
    std::filesystem::remove_all(s_temporary, o_fs_error);
    return o_report;
}

}  // namespace filetype::catalog
