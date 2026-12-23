#include "clues/file_clues.h"
#include "test_harness.h"
#include "util/text.h"
#include "util/zip_reader.h"

#include <cstdint>
#include <cstdlib>
#include <unistd.h>
#include <vector>
#include <zlib.h>

using namespace filetype;

namespace {

std::string make_temp_directory() {
    return filetype_test::make_temp_directory("filetype-clue-test");
}

std::string make_two_entry_zip(const std::vector<std::pair<std::string, std::string>> &o_entries) {
    std::string s_zip;
    struct central_o {
        std::string s_name;
        std::string s_content;
        std::uint32_t u_offset = 0;
    };
    std::vector<central_o> o_central;
    auto append_u16 = [](std::string &s_out, std::uint16_t u_value) {
        s_out.push_back(static_cast<char>(u_value & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 8) & 0xff));
    };
    auto append_u32 = [](std::string &s_out, std::uint32_t u_value) {
        s_out.push_back(static_cast<char>(u_value & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 8) & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 16) & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 24) & 0xff));
    };
    auto crc_of = [](const std::string &s_content) {
        return static_cast<std::uint32_t>(
            ::crc32(::crc32(0L, Z_NULL, 0),
                    reinterpret_cast<const Bytef *>(s_content.data()),
                    static_cast<uInt>(s_content.size())));
    };
    for (const auto &o_entry : o_entries) {
        central_o o_item;
        o_item.s_name = o_entry.first;
        o_item.s_content = o_entry.second;
        o_item.u_offset = static_cast<std::uint32_t>(s_zip.size());
        append_u32(s_zip, 0x04034b50U);
        append_u16(s_zip, 20);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u32(s_zip, crc_of(o_entry.second));
        append_u32(s_zip, static_cast<std::uint32_t>(o_entry.second.size()));
        append_u32(s_zip, static_cast<std::uint32_t>(o_entry.second.size()));
        append_u16(s_zip, static_cast<std::uint16_t>(o_entry.first.size()));
        append_u16(s_zip, 0);
        s_zip += o_entry.first;
        s_zip += o_entry.second;
        o_central.push_back(o_item);
    }
    const std::uint32_t u_central_offset = static_cast<std::uint32_t>(s_zip.size());
    for (const central_o &o_item : o_central) {
        append_u32(s_zip, 0x02014b50U);
        append_u16(s_zip, 20);
        append_u16(s_zip, 20);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u32(s_zip, crc_of(o_item.s_content));
        append_u32(s_zip, static_cast<std::uint32_t>(o_item.s_content.size()));
        append_u32(s_zip, static_cast<std::uint32_t>(o_item.s_content.size()));
        append_u16(s_zip, static_cast<std::uint16_t>(o_item.s_name.size()));
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u16(s_zip, 0);
        append_u32(s_zip, 0);
        append_u32(s_zip, o_item.u_offset);
        s_zip += o_item.s_name;
    }
    const std::uint32_t u_central_size =
        static_cast<std::uint32_t>(s_zip.size()) - u_central_offset;
    append_u32(s_zip, 0x06054b50U);
    append_u16(s_zip, 0);
    append_u16(s_zip, 0);
    append_u16(s_zip, static_cast<std::uint16_t>(o_central.size()));
    append_u16(s_zip, static_cast<std::uint16_t>(o_central.size()));
    append_u32(s_zip, u_central_size);
    append_u32(s_zip, u_central_offset);
    append_u16(s_zip, 0);
    return s_zip;
}

std::string make_deflate_zip(const std::string &s_name, const std::string &s_content,
                             const std::string &s_trailing) {
    z_stream o_stream{};
    if (Z_OK != ::deflateInit2(&o_stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8,
                               Z_DEFAULT_STRATEGY)) {
        return "";
    }
    std::string s_compressed;
    s_compressed.resize(::deflateBound(&o_stream, static_cast<uLong>(s_content.size())) + 1);
    o_stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(s_content.data()));
    o_stream.avail_in = static_cast<uInt>(s_content.size());
    o_stream.next_out = reinterpret_cast<Bytef *>(s_compressed.data());
    o_stream.avail_out = static_cast<uInt>(s_compressed.size());
    const int i_result = ::deflate(&o_stream, Z_FINISH);
    const std::size_t u_size = static_cast<std::size_t>(o_stream.total_out);
    ::deflateEnd(&o_stream);
    if (Z_STREAM_END != i_result) {
        return "";
    }
    s_compressed.resize(u_size);
    s_compressed += s_trailing;
    auto append_u16 = [](std::string &s_out, std::uint16_t u_value) {
        s_out.push_back(static_cast<char>(u_value & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 8) & 0xff));
    };
    auto append_u32 = [](std::string &s_out, std::uint32_t u_value) {
        s_out.push_back(static_cast<char>(u_value & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 8) & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 16) & 0xff));
        s_out.push_back(static_cast<char>((u_value >> 24) & 0xff));
    };
    const std::uint32_t u_crc = static_cast<std::uint32_t>(
        ::crc32(::crc32(0L, Z_NULL, 0),
                reinterpret_cast<const Bytef *>(s_content.data()),
                static_cast<uInt>(s_content.size())));
    std::string s_zip;
    append_u32(s_zip, 0x04034b50U);
    append_u16(s_zip, 20);
    append_u16(s_zip, 0);
    append_u16(s_zip, 8);
    append_u16(s_zip, 0);
    append_u16(s_zip, 0);
    append_u32(s_zip, u_crc);
    append_u32(s_zip, static_cast<std::uint32_t>(s_compressed.size()));
    append_u32(s_zip, static_cast<std::uint32_t>(s_content.size()));
    append_u16(s_zip, static_cast<std::uint16_t>(s_name.size()));
    append_u16(s_zip, 0);
    s_zip += s_name;
    s_zip += s_compressed;
    const std::uint32_t u_central_offset = static_cast<std::uint32_t>(s_zip.size());
    append_u32(s_zip, 0x02014b50U);
    append_u16(s_zip, 20);
    append_u16(s_zip, 20);
    append_u16(s_zip, 0);
    append_u16(s_zip, 8);
    append_u16(s_zip, 0);
    append_u16(s_zip, 0);
    append_u32(s_zip, u_crc);
    append_u32(s_zip, static_cast<std::uint32_t>(s_compressed.size()));
    append_u32(s_zip, static_cast<std::uint32_t>(s_content.size()));
    append_u16(s_zip, static_cast<std::uint16_t>(s_name.size()));
    append_u16(s_zip, 0);
    append_u16(s_zip, 0);
    append_u16(s_zip, 0);
    append_u16(s_zip, 0);
    append_u32(s_zip, 0);
    append_u32(s_zip, 0);
    s_zip += s_name;
    const std::uint32_t u_central_size =
        static_cast<std::uint32_t>(s_zip.size()) - u_central_offset;
    append_u32(s_zip, 0x06054b50U);
    append_u16(s_zip, 0);
    append_u16(s_zip, 0);
    append_u16(s_zip, 1);
    append_u16(s_zip, 1);
    append_u32(s_zip, u_central_size);
    append_u32(s_zip, u_central_offset);
    append_u16(s_zip, 0);
    return s_zip;
}

bool has_token(const std::vector<clues::clue_o> &o_clues, const std::string &s_token) {
    for (const clues::clue_o &o_clue : o_clues) {
        if (o_clue.token() == s_token) {
            return true;
        }
    }
    return false;
}

}  // namespace

int main() {
    const std::string s_base = make_temp_directory();
    EXPECT_FALSE(s_base.empty());
    auto write = [&](const std::string &s_name, const std::string &s_data) {
        const std::string s_path = s_base + "/" + s_name;
        util::write_text_atomic(s_path, s_data);
        return s_path;
    };

    // Filename clues.
    const auto o_makefile = clues::collect_clues(write("Makefile", "all:\n"), "text/plain", "");
    EXPECT_TRUE(!o_makefile.empty() && "filename:makefile" == o_makefile[0].token());
    EXPECT_EQ(std::string("Makefile build file"), o_makefile[0].s_label);
    const auto o_docker = clues::collect_clues(write("Dockerfile", "FROM scratch\n"), "text/plain", "");
    EXPECT_TRUE(!o_docker.empty() && "filename:dockerfile" == o_docker[0].token());
    EXPECT_EQ(std::string("Container recipe"), o_docker[0].s_label);
    const auto o_cmake = clues::collect_clues(write("CMakeLists.txt", "project(x)\n"), "text/plain", "");
    EXPECT_TRUE(!o_cmake.empty() && "filename:cmake" == o_cmake[0].token());
    const auto o_readme = clues::collect_clues(write("README", "hello\n"), "text/plain", "");
    EXPECT_TRUE(!o_readme.empty() && "filename:documentation" == o_readme[0].token());
    const auto o_bashrc = clues::collect_clues(write(".bashrc", "export X=1\n"), "text/plain", "");
    EXPECT_TRUE(!o_bashrc.empty() && "filename:shell-config" == o_bashrc[0].token());
    const auto o_env = clues::collect_clues(write(".env", "X=1\n"), "text/plain", "");
    EXPECT_TRUE(!o_env.empty() && "filename:environment" == o_env[0].token());

    // Shebang clues and env edge cases.
    const auto o_python = clues::collect_clues(write("script", "#!/usr/bin/env python3\nprint(1)\n"),
                                               "text/plain", "");
    EXPECT_TRUE(has_token(o_python, "shebang:python"));
    const auto o_python_version = clues::collect_clues(
        write("script-version", "#!/usr/bin/python3.11\n"), "text/plain", "");
    EXPECT_TRUE(has_token(o_python_version, "shebang:python"));
    for (const std::string &s_program : {std::string("pythonista"), std::string("pypyfoo")}) {
        const auto o_lookalike = clues::collect_clues(
            write("lookalike-" + s_program, "#!/usr/bin/" + s_program + "\n"), "text/plain", "");
        EXPECT_TRUE(!has_token(o_lookalike, "shebang:python"));
        EXPECT_TRUE(1u == o_lookalike.size() && o_lookalike[0].s_mime.empty());
    }
    const auto o_shell = clues::collect_clues(write("shell", "#!/bin/sh\necho hi\n"), "text/plain", "");
    EXPECT_TRUE(has_token(o_shell, "shebang:shell"));
    for (const std::string &s_body : {std::string("#!/usr/bin/env\n"), std::string("#!/usr/bin/env -i\n"),
                                      std::string("#!/usr/bin/env -u FOO\n")}) {
        const auto o_bad = clues::collect_clues(write("bare-env", s_body), "text/plain", "");
        EXPECT_TRUE(o_bad.empty());
    }
    const auto o_unset =
        clues::collect_clues(write("env-unset-py", "#!/usr/bin/env -u FOO python3\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_unset.size() && "shebang:python" == o_unset[0].token());
    const auto o_chdir =
        clues::collect_clues(write("env-chdir-py", "#!/usr/bin/env -C /tmp python3\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_chdir.size() && "shebang:python" == o_chdir[0].token());
    const auto o_split_py = clues::collect_clues(
        write("env-split-py", "#!/usr/bin/env -S \"python3 -u\"\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_split_py.size() && "shebang:python" == o_split_py[0].token() &&
                "text/x-python" == o_split_py[0].s_mime);
    const auto o_inline_split_py = clues::collect_clues(
        write("env-inline-split-py", "#!/usr/bin/env --split-string=python3\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_inline_split_py.size() &&
                "shebang:python" == o_inline_split_py[0].token());
    const auto o_env_eq_tool = clues::collect_clues(
        write("env-eq-tool", "#!/usr/bin/env ./my=tool\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_env_eq_tool.size() && "shebang:my-tool" == o_env_eq_tool[0].token());
    const auto o_env_assign_py = clues::collect_clues(
        write("env-assign-py", "#!/usr/bin/env FOO=bar python3\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_env_assign_py.size() && "shebang:python" == o_env_assign_py[0].token());
    const auto o_env_attached_split = clues::collect_clues(
        write("env-attached-split", "#!/usr/bin/env -S'python3 -u'\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_env_attached_split.size() &&
                "shebang:python" == o_env_attached_split[0].token());
    const auto o_env_argv0 = clues::collect_clues(
        write("env-argv0-py", "#!/usr/bin/env -a fake python3\n"), "text/plain", "");
    EXPECT_TRUE(1u == o_env_argv0.size() && "shebang:python" == o_env_argv0[0].token());

    // Signature clue.
    std::string s_elf = "\x7f" "ELF";
    s_elf.append(4, '\0');
    s_elf += "AI\x02";
    s_elf.append(500, '\0');
    const auto o_appimage = clues::collect_clues(write("bundle", s_elf), "application/x-executable", "");
    EXPECT_TRUE(!o_appimage.empty() && o_appimage[0].token() == "signature:appimage");
    EXPECT_EQ(std::string("application/vnd.appimage"), o_appimage[0].s_mime);

    // Container clues.
    const auto o_epub = clues::collect_clues(
        write("book", make_two_entry_zip({{"mimetype", "application/epub+zip"},
                                          {"content.opf", "<package/>"}})),
        "application/zip", ".epub");
    EXPECT_TRUE(has_token(o_epub, "container:epub"));
    const auto o_jar = clues::collect_clues(
        write("archive", make_two_entry_zip({{"META-INF/MANIFEST.MF", "Manifest-Version: 1.0\n"},
                                             {"Main.class", "\xca\xfe\xba\xbe"}})),
        "application/zip", "");
    EXPECT_TRUE(has_token(o_jar, "container:jar"));
    const auto o_word = clues::collect_clues(
        write("document", make_two_entry_zip({{"[Content_Types].xml", "<Types/>"},
                                              {"word/document.xml", "<w:document/>"}})),
        "application/zip", "");
    EXPECT_TRUE(has_token(o_word, "container:word"));
    const auto o_lookalike = clues::collect_clues(
        write("lookalike", make_two_entry_zip({{"word/document.xml", "<w:document/>"}})),
        "application/zip", "");
    EXPECT_TRUE(!has_token(o_lookalike, "container:word"));
    const auto o_odf = clues::collect_clues(
        write("odt", make_two_entry_zip({{"mimetype", "application/vnd.oasis.opendocument.text"}})),
        "application/zip", "");
    EXPECT_TRUE(has_token(o_odf, "container:odf-text"));

    // Bounds: many members, truncated headers, oversized mimetype.
    std::vector<std::pair<std::string, std::string>> o_many;
    for (int i_index = 0; i_index < 2001; ++i_index) {
        o_many.emplace_back("part-" + std::to_string(i_index) + ".txt", "");
    }
    o_many.emplace_back("mimetype", "application/epub+zip");
    const auto o_many_clues = clues::collect_clues(
        write("many.zip", make_two_entry_zip(o_many)), "application/zip", "");
    EXPECT_TRUE(o_many_clues.empty());
    const auto o_truncated = clues::collect_clues(write("truncated", "PK\x03\x04"),
                                                  "application/zip", "");
    EXPECT_TRUE(o_truncated.empty());
    const auto o_bomb = clues::collect_clues(
        write("bomb.zip", make_two_entry_zip({{"mimetype", std::string(300, 'x')}})),
        "application/zip", "");
    EXPECT_TRUE(o_bomb.empty());
    const auto o_hostile = clues::collect_clues(
        write("hostile.zip", make_two_entry_zip({{"../escaped-sentinel", "escape\n"},
                                                 {"run.sh", "#!/bin/sh\ntouch sentinel\n"}})),
        "application/zip", "");
    EXPECT_TRUE(o_hostile.empty());
    EXPECT_FALSE(util::path_exists(s_base + "/../escaped-sentinel"));

    // ZIP reader bounds: central-directory extra and comment lengths must fit
    // inside the declared central directory.
    const std::string s_good_zip = make_two_entry_zip({{"a.txt", "one"}});
    util::zip_archive_c o_zip;
    std::string s_zip_error;
    EXPECT_TRUE(o_zip.load_bytes(s_good_zip, 10, s_zip_error));
    std::string s_empty_zip("PK\x05\x06", 4);
    s_empty_zip.append(18, '\0');
    util::zip_archive_c o_empty_zip;
    EXPECT_TRUE(o_empty_zip.load_bytes(s_empty_zip, 10, s_zip_error));
    EXPECT_TRUE(o_empty_zip.entries().empty());
    const std::string s_deflate_zip = make_deflate_zip("a.txt", "deflated content", "");
    EXPECT_TRUE(!s_deflate_zip.empty());
    util::zip_archive_c o_deflate_zip;
    EXPECT_TRUE(o_deflate_zip.load_bytes(s_deflate_zip, 10, s_zip_error));
    const auto *p_deflate_entry = o_deflate_zip.find("a.txt");
    EXPECT_TRUE(nullptr != p_deflate_entry);
    if (nullptr != p_deflate_entry) {
        std::string s_extracted;
        EXPECT_TRUE(o_deflate_zip.extract(*p_deflate_entry, s_extracted, s_zip_error));
        EXPECT_EQ(std::string("deflated content"), s_extracted);
    }
    const std::string s_trailing_zip = make_deflate_zip("a.txt", "deflated content", "x");
    util::zip_archive_c o_trailing_zip;
    EXPECT_TRUE(o_trailing_zip.load_bytes(s_trailing_zip, 10, s_zip_error));
    const auto *p_trailing_entry = o_trailing_zip.find("a.txt");
    EXPECT_TRUE(nullptr != p_trailing_entry);
    if (nullptr != p_trailing_entry) {
        std::string s_extracted;
        EXPECT_FALSE(o_trailing_zip.extract(*p_trailing_entry, s_extracted, s_zip_error));
        EXPECT_CONTAINS(s_zip_error, "deflate stream has trailing data");
    }
    const auto *p_good_entry = o_zip.find("a.txt");
    EXPECT_TRUE(nullptr != p_good_entry);
    if (nullptr != p_good_entry) {
        std::string s_extracted;
        EXPECT_TRUE(o_zip.extract(*p_good_entry, s_extracted, s_zip_error));
        EXPECT_EQ(std::string("one"), s_extracted);
    }
    auto find_signature = [](const std::string &s_data, char c_third, char c_fourth) {
        for (std::size_t u_at = 0; u_at + 4 <= s_data.size(); ++u_at) {
            if ('P' == s_data[u_at] && 'K' == s_data[u_at + 1] &&
                c_third == s_data[u_at + 2] && c_fourth == s_data[u_at + 3]) {
                return u_at;
            }
        }
        return std::string::npos;
    };
    auto put_u16 = [](std::string &s_data, std::size_t u_at, std::uint16_t u_value) {
        s_data[u_at] = static_cast<char>(u_value & 0xff);
        s_data[u_at + 1] = static_cast<char>((u_value >> 8) & 0xff);
    };
    auto get_u32 = [](const std::string &s_data, std::size_t u_at) {
        return static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at])) |
               (static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at + 1])) << 8) |
               (static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at + 2])) << 16) |
               (static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at + 3])) << 24);
    };
    auto put_u32 = [](std::string &s_data, std::size_t u_at, std::uint32_t u_value) {
        s_data[u_at] = static_cast<char>(u_value & 0xff);
        s_data[u_at + 1] = static_cast<char>((u_value >> 8) & 0xff);
        s_data[u_at + 2] = static_cast<char>((u_value >> 16) & 0xff);
        s_data[u_at + 3] = static_cast<char>((u_value >> 24) & 0xff);
    };
    const std::size_t u_end = find_signature(s_good_zip, '\x05', '\x06');
    EXPECT_TRUE(std::string::npos != u_end);
    if (std::string::npos != u_end) {
        std::string s_multi_disk = s_good_zip;
        put_u16(s_multi_disk, u_end + 4, 1);
        util::zip_archive_c o_multi_disk_zip;
        EXPECT_FALSE(o_multi_disk_zip.load_bytes(s_multi_disk, 10, s_zip_error));
        EXPECT_CONTAINS(s_zip_error, "multi-disk");
        std::string s_bad_count = s_good_zip;
        put_u16(s_bad_count, u_end + 8, 2);
        util::zip_archive_c o_bad_count_zip;
        EXPECT_FALSE(o_bad_count_zip.load_bytes(s_bad_count, 10, s_zip_error));
        EXPECT_CONTAINS(s_zip_error, "counts");
        std::string s_overlap = s_good_zip;
        put_u32(s_overlap, u_end + 12, get_u32(s_overlap, u_end + 12) + 22);
        util::zip_archive_c o_overlap_zip;
        EXPECT_FALSE(o_overlap_zip.load_bytes(s_overlap, 10, s_zip_error));
        EXPECT_CONTAINS(s_zip_error, "overlaps the end record");
        std::string s_cd_trailing = s_good_zip;
        s_cd_trailing.insert(u_end, 1, '\0');
        put_u32(s_cd_trailing, u_end + 1 + 12, get_u32(s_cd_trailing, u_end + 1 + 12) + 1);
        util::zip_archive_c o_cd_trailing_zip;
        EXPECT_FALSE(o_cd_trailing_zip.load_bytes(s_cd_trailing, 10, s_zip_error));
        EXPECT_CONTAINS(s_zip_error, "trailing data");
        std::string s_with_comment = s_good_zip;
        std::string s_comment = "PK\x05\x06";
        s_comment.append(18, '\0');
        s_comment += "comment";
        put_u16(s_with_comment, u_end + 20,
                static_cast<std::uint16_t>(s_comment.size()));
        s_with_comment += s_comment;
        util::zip_archive_c o_comment_zip;
        EXPECT_TRUE(o_comment_zip.load_bytes(s_with_comment, 10, s_zip_error));
        EXPECT_EQ(1u, o_comment_zip.entries().size());
        EXPECT_TRUE(nullptr != o_comment_zip.find("a.txt"));
    }
    const std::size_t u_central = find_signature(s_good_zip, '\x01', '\x02');
    EXPECT_TRUE(std::string::npos != u_central);
    if (std::string::npos != u_central) {
        std::string s_bad_extra = s_good_zip;
        put_u16(s_bad_extra, u_central + 30, 0xffff);
        EXPECT_FALSE(o_zip.load_bytes(s_bad_extra, 10, s_zip_error));
        EXPECT_CONTAINS(s_zip_error, "central directory");
        std::string s_bad_comment = s_good_zip;
        put_u16(s_bad_comment, u_central + 32, 0xffff);
        EXPECT_FALSE(o_zip.load_bytes(s_bad_comment, 10, s_zip_error));
        EXPECT_CONTAINS(s_zip_error, "central directory");
        std::string s_bad_crc = s_good_zip;
        s_bad_crc[u_central + 16] = static_cast<char>(s_bad_crc[u_central + 16] ^ 0xff);
        util::zip_archive_c o_bad_crc_zip;
        EXPECT_TRUE(o_bad_crc_zip.load_bytes(s_bad_crc, 10, s_zip_error));
        const auto *p_bad_entry = o_bad_crc_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_entry);
        if (nullptr != p_bad_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(o_bad_crc_zip.extract(*p_bad_entry, s_bad_out, s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "checksum");
        }
        std::string s_bad_size = s_good_zip;
        s_bad_size[u_central + 24] = static_cast<char>(s_bad_size[u_central + 24] ^ 0xff);
        util::zip_archive_c o_bad_size_zip;
        EXPECT_TRUE(o_bad_size_zip.load_bytes(s_bad_size, 10, s_zip_error));
        const auto *p_bad_size_entry = o_bad_size_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_size_entry);
        if (nullptr != p_bad_size_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(o_bad_size_zip.extract(*p_bad_size_entry, s_bad_out, s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "sizes do not match");
        }
        std::string s_bad_encrypted = s_good_zip;
        put_u16(s_bad_encrypted, u_central + 8, 1);
        util::zip_archive_c o_bad_encrypted_zip;
        EXPECT_TRUE(o_bad_encrypted_zip.load_bytes(s_bad_encrypted, 10, s_zip_error));
        const auto *p_bad_encrypted_entry = o_bad_encrypted_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_encrypted_entry);
        if (nullptr != p_bad_encrypted_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(
                o_bad_encrypted_zip.extract(*p_bad_encrypted_entry, s_bad_out, s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "encrypted");
        }
        std::string s_bad_local = s_good_zip;
        s_bad_local[30] = 'b';
        util::zip_archive_c o_bad_local_zip;
        EXPECT_TRUE(o_bad_local_zip.load_bytes(s_bad_local, 10, s_zip_error));
        const auto *p_bad_local_entry = o_bad_local_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_local_entry);
        if (nullptr != p_bad_local_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(o_bad_local_zip.extract(*p_bad_local_entry, s_bad_out, s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "local header name");
        }
        std::string s_bad_local_sizes = s_good_zip;
        s_bad_local_sizes[18] = 4;
        util::zip_archive_c o_bad_local_sizes_zip;
        EXPECT_TRUE(o_bad_local_sizes_zip.load_bytes(s_bad_local_sizes, 10, s_zip_error));
        const auto *p_bad_local_sizes_entry = o_bad_local_sizes_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_local_sizes_entry);
        if (nullptr != p_bad_local_sizes_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(
                o_bad_local_sizes_zip.extract(*p_bad_local_sizes_entry, s_bad_out, s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "local header sizes");
        }
        std::string s_bad_local_method = s_good_zip;
        put_u16(s_bad_local_method, 8, 8);
        util::zip_archive_c o_bad_local_method_zip;
        EXPECT_TRUE(o_bad_local_method_zip.load_bytes(s_bad_local_method, 10, s_zip_error));
        const auto *p_bad_local_method_entry = o_bad_local_method_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_local_method_entry);
        if (nullptr != p_bad_local_method_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(o_bad_local_method_zip.extract(*p_bad_local_method_entry, s_bad_out,
                                                        s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "local header compression method");
        }
        std::string s_bad_local_flags = s_good_zip;
        put_u16(s_bad_local_flags, 6, 8);
        util::zip_archive_c o_bad_local_flags_zip;
        EXPECT_TRUE(o_bad_local_flags_zip.load_bytes(s_bad_local_flags, 10, s_zip_error));
        const auto *p_bad_local_flags_entry = o_bad_local_flags_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_local_flags_entry);
        if (nullptr != p_bad_local_flags_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(o_bad_local_flags_zip.extract(*p_bad_local_flags_entry, s_bad_out,
                                                       s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "local header flags");
        }
        std::string s_bad_local_crc = s_good_zip;
        s_bad_local_crc[14] = static_cast<char>(s_bad_local_crc[14] ^ 0xff);
        util::zip_archive_c o_bad_local_crc_zip;
        EXPECT_TRUE(o_bad_local_crc_zip.load_bytes(s_bad_local_crc, 10, s_zip_error));
        const auto *p_bad_local_crc_entry = o_bad_local_crc_zip.find("a.txt");
        EXPECT_TRUE(nullptr != p_bad_local_crc_entry);
        if (nullptr != p_bad_local_crc_entry) {
            std::string s_bad_out;
            EXPECT_FALSE(o_bad_local_crc_zip.extract(*p_bad_local_crc_entry, s_bad_out,
                                                     s_zip_error));
            EXPECT_CONTAINS(s_zip_error, "local header checksum");
        }
    }
    EXPECT_FALSE(o_zip.load_file_bounded(s_base + "/book", 1, 10, s_zip_error));
    EXPECT_CONTAINS(s_zip_error, "too large");
    EXPECT_FALSE(o_zip.load_file_bounded(s_base, 1024, 10, s_zip_error));
    EXPECT_CONTAINS(s_zip_error, "not a regular file");
    return filetype_test::finish("clue-test");
}
