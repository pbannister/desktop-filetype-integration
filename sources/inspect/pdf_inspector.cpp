#include "inspect/pdf_inspector.h"

#include "util/text.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace filetype::inspect {

namespace {

bool is_pdf(const std::string &s_data) {
    return 5 <= s_data.size() && 0 == s_data.compare(0, 5, "%PDF-");
}

std::size_t find_object(const std::string &s_data, const std::string &s_id) {
    const std::string s_marker = "\n" + s_id + " 0 obj";
    std::size_t u_position = s_data.find(s_marker);
    if (std::string::npos == u_position && 0 == s_data.compare(0, s_id.size() + 6, s_id + " 0 obj")) {
        u_position = 0;
    }
    if (std::string::npos != u_position) {
        return u_position + 1;
    }
    const std::string s_alt = s_id + " 0 obj";
    return s_data.find(s_alt);
}

std::string object_body(const std::string &s_data, const std::string &s_id) {
    const std::size_t u_start = find_object(s_data, s_id);
    if (std::string::npos == u_start) {
        return "";
    }
    const std::size_t u_body = s_data.find("\n", u_start);
    if (std::string::npos == u_body) {
        return "";
    }
    const std::size_t u_end = s_data.find("endobj", u_body);
    if (std::string::npos == u_end) {
        return "";
    }
    return s_data.substr(u_body, u_end - u_body);
}

std::string pdf_string_after(const std::string &s_data, const std::string &s_key) {
    const std::size_t u_key = s_data.find(s_key);
    if (std::string::npos == u_key) {
        return "";
    }
    std::size_t u_start = u_key + s_key.size();
    while (u_start < s_data.size() && std::isspace(static_cast<unsigned char>(s_data[u_start]))) {
        ++u_start;
    }
    if (u_start >= s_data.size() || '(' != s_data[u_start]) {
        return "";
    }
    std::string s_result;
    int i_depth = 0;
    for (std::size_t u_index = u_start; u_index < s_data.size() && u_index - u_start < 512;
         ++u_index) {
        const char c = s_data[u_index];
        if ('\\' == c && u_index + 1 < s_data.size()) {
            ++u_index;
            const char c_next = s_data[u_index];
            if ('n' == c_next) {
                s_result += '\n';
            } else if ('r' == c_next) {
                s_result += '\r';
            } else if ('t' == c_next) {
                s_result += '\t';
            } else {
                s_result += c_next;
            }
            continue;
        }
        if ('(' == c) {
            ++i_depth;
            if (1 == i_depth) {
                continue;
            }
        } else if (')' == c) {
            --i_depth;
            if (0 == i_depth) {
                break;
            }
        }
        s_result += c;
    }
    return util::trim(s_result);
}

struct page_o {
    std::string s_body;
    int i_rotation = 0;
};

std::vector<page_o> pages_of(const std::string &s_data) {
    std::vector<page_o> o_pages;
    std::size_t u_search = 0;
    while (std::string::npos != (u_search = s_data.find("/Type /Page", u_search))) {
        const std::size_t u_after = u_search + 11;
        if (u_after < s_data.size() && std::isalnum(static_cast<unsigned char>(s_data[u_after])) &&
            's' != s_data[u_search + 11]) {
            u_search = u_after;
            continue;
        }
        if (u_after < s_data.size() && 's' == s_data[u_after]) {
            u_search = u_after;
            continue;
        }
        const std::size_t u_obj = s_data.rfind(" 0 obj", u_search);
        std::size_t u_start = std::string::npos;
        if (std::string::npos != u_obj) {
            const std::size_t u_line = s_data.rfind('\n', u_obj);
            u_start = (std::string::npos == u_line) ? 0 : u_line + 1;
        }
        const std::size_t u_end = s_data.find("endobj", u_search);
        if (std::string::npos == u_start || std::string::npos == u_end) {
            break;
        }
        page_o o_page;
        o_page.s_body = s_data.substr(u_start, u_end - u_start);
        const std::size_t u_rotate = o_page.s_body.find("/Rotate ");
        if (std::string::npos != u_rotate) {
            const std::string s_rest = o_page.s_body.substr(u_rotate + 8);
            o_page.i_rotation = std::atoi(s_rest.c_str());
            o_page.i_rotation %= 360;
            if (0 > o_page.i_rotation) {
                o_page.i_rotation += 360;
            }
        }
        o_pages.push_back(o_page);
        u_search = u_end + 6;
    }
    return o_pages;
}

bool stream_has_text(const std::string &s_data, const std::string &s_page_body) {
    std::vector<std::string> o_content_ids;
    const std::size_t u_contents = s_page_body.find("/Contents");
    if (std::string::npos == u_contents) {
        return false;
    }
    const std::size_t u_end = s_page_body.find(">>", u_contents);
    const std::string s_contents =
        s_page_body.substr(u_contents, std::string::npos == u_end ? std::string::npos : u_end - u_contents);
    for (std::size_t u_index = 0; u_index < s_contents.size();) {
        if (!std::isalnum(static_cast<unsigned char>(s_contents[u_index]))) {
            ++u_index;
            continue;
        }
        std::size_t u_start = u_index;
        while (u_index < s_contents.size() &&
               std::isdigit(static_cast<unsigned char>(s_contents[u_index]))) {
            ++u_index;
        }
        if (u_start < u_index && u_index + 4 <= s_contents.size() &&
            0 == s_contents.compare(u_index, 4, " 0 R")) {
            o_content_ids.push_back(s_contents.substr(u_start, u_index - u_start));
        }
        while (u_index < s_contents.size() &&
               std::isalnum(static_cast<unsigned char>(s_contents[u_index]))) {
            ++u_index;
        }
    }
    for (const std::string &s_id : o_content_ids) {
        const std::string s_body = object_body(s_data, s_id);
        if (s_body.empty()) {
            continue;
        }
        const bool b_filtered = std::string::npos != s_body.find("/Filter");
        const bool b_bt = std::string::npos != s_body.find("BT") ||
                          std::string::npos != s_body.find("\nBT");
        const bool b_show = std::string::npos != s_body.find("Tj") ||
                            std::string::npos != s_body.find("TJ");
        if (b_bt && b_show && !b_filtered) {
            return true;
        }
    }
    return false;
}

bool page_has_image(const std::string &s_page_body) {
    return std::string::npos != s_page_body.find("/XObject") ||
           std::string::npos != s_page_body.find(" Do");
}

}  // namespace

json::value_c inspection_o::to_json() const {
    auto o_value = json::value_c::make_object();
    o_value.set_member("ok", json::value_c::make_boolean(b_ok));
    o_value.set_member("status", json::value_c::make_string(s_status));
    o_value.set_member("path", json::value_c::make_string(s_path));
    o_value.set_member("mime", json::value_c::make_string(s_mime));
    o_value.set_member("size", json::value_c::make_int(static_cast<int>(u_size)));
    o_value.set_member("limit_reached", json::value_c::make_boolean(b_limit_reached));
    auto o_limits = json::value_c::make_object();
    o_limits.set_member("max_pages", json::value_c::make_int(i_max_pages));
    o_limits.set_member("max_bytes", json::value_c::make_int(static_cast<int>(u_max_bytes)));
    o_value.set_member("limits", o_limits);
    auto o_sampling = json::value_c::make_object();
    o_sampling.set_member("pages_examined", json::value_c::make_int(i_sampled_pages));
    o_sampling.set_member("pages_total", json::value_c::make_int(i_pages));
    o_sampling.set_member("complete", json::value_c::make_boolean(!b_limit_reached &&
                                                                    i_pages <= i_sampled_pages));
    o_sampling.set_member("scope", json::value_c::make_string(s_text_scope));
    o_value.set_member("sampling", o_sampling);
    auto o_properties = json::value_c::make_object();
    o_properties.set_member("title", json::value_c::make_string(s_title));
    o_properties.set_member("author", json::value_c::make_string(s_author));
    o_properties.set_member("page_count", json::value_c::make_int(i_pages));
    o_properties.set_member("page_size", json::value_c::make_string(s_page_size));
    auto o_rotations_value = json::value_c::make_array();
    for (const int i_rotation : o_rotations) {
        o_rotations_value.append_item(json::value_c::make_int(i_rotation));
    }
    o_properties.set_member("rotations", o_rotations_value);
    o_properties.set_member("encrypted", json::value_c::make_boolean(b_encrypted));
    o_properties.set_member("forms", json::value_c::make_boolean(b_has_forms));
    o_properties.set_member("annotations", json::value_c::make_int(i_annotations));
    o_properties.set_member("embedded_images", json::value_c::make_int(i_images));
    o_value.set_member("properties", o_properties);
    auto o_text = json::value_c::make_object();
    o_text.set_member("status", json::value_c::make_string(s_text_layer));
    o_text.set_member("pages_with_text", json::value_c::make_int(i_text_pages));
    o_text.set_member("pages_with_images", json::value_c::make_int(i_image_pages));
    o_text.set_member("scope", json::value_c::make_string(s_text_scope));
    o_text.set_member("complete", json::value_c::make_boolean(!b_limit_reached &&
                                                               i_pages <= i_sampled_pages));
    o_value.set_member("text_layer", o_text);
    auto o_notes_value = json::value_c::make_array();
    for (const std::string &s_note : o_notes) {
        o_notes_value.append_item(json::value_c::make_string(s_note));
    }
    o_value.set_member("notes", o_notes_value);
    if (!s_error.empty()) {
        o_value.set_member("error", json::value_c::make_string(s_error));
    }
    return o_value;
}

inspection_o inspect_pdf(const std::string &s_path, int i_max_pages, std::size_t u_max_bytes) {
    inspection_o o_result;
    o_result.s_path = s_path;
    o_result.i_max_pages = i_max_pages;
    o_result.u_max_bytes = u_max_bytes;
    std::ifstream o_stream(s_path, std::ios::binary);
    if (!o_stream) {
        o_result.s_status = "error";
        o_result.s_error = "cannot read file";
        return o_result;
    }
    std::string s_data;
    char o_buffer[4096];
    while (o_stream && s_data.size() < u_max_bytes) {
        const std::size_t u_want = std::min(sizeof(o_buffer), u_max_bytes - s_data.size());
        o_stream.read(o_buffer, static_cast<std::streamsize>(u_want));
        s_data.append(o_buffer, static_cast<std::size_t>(o_stream.gcount()));
        if (o_stream.gcount() < static_cast<std::streamsize>(u_want)) {
            break;
        }
    }
    o_stream.seekg(0, std::ios::end);
    const std::streamoff o_end = o_stream.tellg();
    if (o_end > 0) {
        o_result.u_size = static_cast<std::size_t>(o_end);
    }
    o_result.b_limit_reached = o_result.u_size > u_max_bytes;
    if (o_result.u_size > u_max_bytes) {
        o_result.s_status = "incomplete";
        o_result.b_limit_reached = true;
        o_result.o_notes.push_back("File size exceeds the inspection limit; only the first " +
                                   std::to_string(u_max_bytes) + " bytes were examined.");
    }
    if (!is_pdf(s_data)) {
        o_result.s_status = "error";
        o_result.s_error = "not a PDF document";
        return o_result;
    }
    o_result.b_ok = true;
    if ("incomplete" != o_result.s_status) {
        o_result.s_status = "ok";
    }
    const std::vector<page_o> o_pages = pages_of(s_data);
    o_result.i_pages = static_cast<int>(o_pages.size());
    o_result.s_title = pdf_string_after(s_data, "/Title");
    o_result.s_author = pdf_string_after(s_data, "/Author");
    const std::size_t u_media = s_data.find("/MediaBox");
    if (std::string::npos != u_media) {
        const std::size_t u_open = s_data.find('[', u_media);
        const std::size_t u_close = s_data.find(']', u_media);
        if (std::string::npos != u_open && std::string::npos != u_close && u_open < u_close) {
            const std::string s_box = s_data.substr(u_open + 1, u_close - u_open - 1);
            std::istringstream o_box_stream(s_box);
            std::vector<double> o_values;
            double d_value = 0.0;
            while (o_box_stream >> d_value && 4 > o_values.size()) {
                o_values.push_back(d_value);
            }
            if (4 == o_values.size()) {
                std::ostringstream o_size;
                o_size << (o_values[2] - o_values[0]) << " x " << (o_values[3] - o_values[1])
                       << " pts";
                o_result.s_page_size = o_size.str();
            }
        }
    }
    o_result.b_encrypted = std::string::npos != s_data.find("/Encrypt");
    o_result.b_has_forms = std::string::npos != s_data.find("/AcroForm");
    std::size_t u_annot = 0;
    while (std::string::npos != (u_annot = s_data.find("/Subtype /Text", u_annot))) {
        ++o_result.i_annotations;
        u_annot += 12;
    }
    if (0 == o_result.i_annotations &&
        std::string::npos != s_data.find("/Annots")) {
        o_result.i_annotations = 1;
    }
    std::size_t u_image = 0;
    while (std::string::npos != (u_image = s_data.find("/Subtype /Image", u_image))) {
        ++o_result.i_images;
        u_image += 15;
    }
    o_result.b_has_embedded_images = 0 < o_result.i_images;
    const int i_sample_count =
        std::min<int>(o_result.i_pages, std::max(0, i_max_pages));
    o_result.i_sampled_pages = i_sample_count;
    if (0 == o_result.i_pages) {
        o_result.s_text_layer = "not examined";
        o_result.s_text_scope = "no pages found";
    } else if (0 == i_max_pages) {
        o_result.s_text_layer = "not examined";
        o_result.s_text_scope = "analysis disabled by page limit";
    } else {
        std::vector<bool> o_text_pages;
        for (int i_page = 0; i_page < i_sample_count; ++i_page) {
            const bool b_text = stream_has_text(s_data, o_pages[static_cast<std::size_t>(i_page)].s_body);
            const bool b_image = page_has_image(o_pages[static_cast<std::size_t>(i_page)].s_body);
            o_text_pages.push_back(b_text);
            if (b_text) {
                ++o_result.i_text_pages;
            }
            if (b_image) {
                ++o_result.i_image_pages;
            }
            o_result.o_rotations.push_back(o_pages[static_cast<std::size_t>(i_page)].i_rotation);
        }
        if (i_sample_count < o_result.i_pages) {
            o_result.s_status = "partial";
            o_result.b_limit_reached = true;
            o_result.s_text_scope = "first " + std::to_string(i_sample_count) + " of " +
                                    std::to_string(o_result.i_pages) + " pages";
            o_result.o_notes.push_back(
                "Only the first " + std::to_string(i_sample_count) + " of " +
                std::to_string(o_result.i_pages) + " pages were examined.");
        } else {
            o_result.s_text_scope = "all " + std::to_string(i_sample_count) + " pages";
        }
        const int i_with_text = o_result.i_text_pages;
        const int i_without_text = i_sample_count - i_with_text;
        if (0 < i_with_text && 0 == i_without_text) {
            o_result.s_text_layer = "present";
        } else if (0 == i_with_text) {
            o_result.s_text_layer = (0 < o_result.i_image_pages) ? "absent" : "unknown";
            if (0 == o_result.i_image_pages) {
                o_result.o_notes.push_back(
                    "No text operators were found on the sampled pages; the pages may use an unsupported encoding.");
            }
        } else {
            o_result.s_text_layer = "mixed";
            o_result.o_notes.push_back(
                "Some sampled pages contain text and others do not; inspect the sampled scope before concluding.");
        }
        if (o_result.b_encrypted) {
            o_result.s_text_layer = "unknown";
            o_result.o_notes.push_back("The document is encrypted; content was not decoded.");
        } else if (i_sample_count < o_result.i_pages) {
            o_result.s_text_layer = "incomplete";
        }
    }
    if (o_result.i_images > 0 && 0 == o_result.i_image_pages && 0 == o_result.i_text_pages &&
        0 < o_result.i_pages) {
        o_result.o_notes.push_back("Embedded images were listed but page placement was not confirmed.");
    }
    return o_result;
}

}  // namespace filetype::inspect
