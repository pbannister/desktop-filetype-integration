#include "identify/file_identifier.h"
#include "test_harness.h"
#include "util/text.h"

#include <algorithm>
#include <cstdlib>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>

using namespace filetype;

int main() {
    const char *s_fixtures = std::getenv("FILETYPE_FIXTURES");
    if (nullptr == s_fixtures) {
        std::cerr << "identifier-test: FILETYPE_FIXTURES is not set\n";
        return 1;
    }
    const std::string s_dir = s_fixtures;
    const mime::type_index_c o_index = mime::type_index_c::load();
    auto identify_fixture = [&](const std::string &s_name) {
        return identify::identify(s_dir + "/" + s_name, o_index);
    };
    auto expect_mime = [&](const std::string &s_name, const std::string &s_mime) {
        const identify::identification_o o_id = identify_fixture(s_name);
        EXPECT_EQ(s_mime, o_id.s_mime);
        return o_id;
    };

    const auto o_png = expect_mime("sample.png", "image/png");
    EXPECT_EQ(std::string("agreement"), o_png.s_source);
    EXPECT_EQ(std::string("PNG image"), o_png.s_description);
    EXPECT_EQ(std::string("image"), o_png.s_category);
    expect_mime("sample.pdf", "application/pdf");
    const auto o_md = expect_mime("sample.md", "text/markdown");
    EXPECT_EQ(std::string("name"), o_md.s_source);
    const auto o_py = expect_mime("sample.py", "text/x-python");
    EXPECT_EQ(std::string("text/x-python"), o_py.o_extension.s_mime);
    const auto o_renamed = expect_mime("sample-renamed.txt", "image/png");
    EXPECT_TRUE(o_renamed.b_has_conflict);
    EXPECT_EQ(std::string("text/plain"), o_renamed.o_conflict.s_name_mime);
    EXPECT_EQ(std::string("content"), o_renamed.s_source);
    EXPECT_EQ(std::string("image/png"), o_renamed.o_magic.s_mime);
    EXPECT_EQ(std::string("text/plain"), o_renamed.o_extension.s_mime);
    EXPECT_FALSE(o_renamed.o_reasons.empty());
    const auto o_empty = expect_mime("sample-empty.png", "image/png");
    EXPECT_EQ(std::string("image/png"), o_empty.o_extension.s_mime);
    const auto o_container = expect_mime(
        "sample-container.docx",
        "application/vnd.openxmlformats-officedocument.wordprocessingml.document");
    EXPECT_EQ(std::string("application/zip"), o_container.o_magic.s_mime);
    expect_mime("sample.docx",
                "application/vnd.openxmlformats-officedocument.wordprocessingml.document");
    const auto o_tar = expect_mime("sample.tar.gz", "application/x-compressed-tar");
    EXPECT_EQ(std::string("tar.gz"), o_tar.o_extension.s_suffix);
    const auto o_custom = expect_mime("sample.custom", "application/x-custom-format");
    EXPECT_TRUE(o_custom.o_extension.known());
    const auto o_missing = identify::identify(s_dir + "/does-not-exist.xyz", o_index);
    EXPECT_FALSE(o_missing.b_exists);
    EXPECT_EQ(std::string("application/x-missing-file"), o_missing.s_mime);
    EXPECT_EQ(std::string("filesystem"), o_missing.s_source);
    EXPECT_TRUE(o_missing.to_json().to_text().find("\"schema\"") == std::string::npos);

    // Template/script language identification.
    const auto o_template = expect_mime("sample-template.php", "application/x-php");
    EXPECT_EQ(std::string("PHP script"), o_template.s_description);
    EXPECT_EQ(std::string("name"), o_template.s_source);
    EXPECT_FALSE(o_template.b_has_conflict);
    expect_mime("sample-code.php", "application/x-php");
    EXPECT_EQ(std::string("code"), expect_mime("sample-page.jsp", "application/x-jsp").s_category);
    expect_mime("sample-view.vue", "application/x-vue");
    expect_mime("sample-template.erb", "application/x-erb");
    expect_mime("sample-component.jsx", "application/x-jsx");
    expect_mime("sample-component.tsx", "application/x-tsx");
    expect_mime("sample-tileset.tsx", "application/x-tiled-tsx");
    expect_mime("sample-page.shtml", "application/x-ssi");

    // AppImage.
    const auto o_appimage = expect_mime("sample.AppImage", "application/vnd.appimage");
    EXPECT_EQ(std::string("AppImage application bundle"), o_appimage.s_description);
    EXPECT_EQ(std::string("package"), o_appimage.s_category);
    EXPECT_FALSE(o_appimage.b_has_conflict);

    // AI models.
    const std::vector<std::tuple<std::string, std::string, std::string>> o_models = {
        {"gguf", "application/x-gguf", "GGUF model"},
        {"ggml", "application/x-ggml", "GGML model"},
        {"safetensors", "application/x-safetensors", "Safetensors model"},
        {"onnx", "application/x-onnx", "ONNX model"},
        {"tflite", "application/x-tflite", "TensorFlow Lite model"},
        {"mlmodel", "application/x-mlmodel", "Core ML model"},
        {"keras", "application/x-keras", "Keras model"},
        {"pth", "application/x-pytorch", "PyTorch model"},
        {"ckpt", "application/x-torch-checkpoint", "PyTorch checkpoint"}};
    for (const auto &o_model : o_models) {
        const auto o_id = expect_mime("sample." + std::get<0>(o_model), std::get<1>(o_model));
        EXPECT_EQ(std::get<2>(o_model), o_id.s_description);
        EXPECT_EQ(std::string("ai"), o_id.s_category);
        EXPECT_EQ(std::string("name"), o_id.s_source);
    }
    EXPECT_EQ(std::string("gguf"), expect_mime("sample.gguf", "application/x-gguf").o_extension.s_suffix);

    // KML and Wallet.
    const auto o_kml = expect_mime("sample.kml", "application/vnd.google-earth.kml+xml");
    EXPECT_EQ(std::string("KML geographic data"), o_kml.s_description);
    EXPECT_EQ(std::string("data"), o_kml.s_category);
    const auto o_pkpass = expect_mime("sample.pkpass", "application/vnd.apple.pkpass");
    EXPECT_EQ(std::string("Apple Wallet pass"), o_pkpass.s_description);
    EXPECT_EQ(std::string("wallet"), o_pkpass.s_category);
    EXPECT_EQ(std::string("wallet"), expect_mime("sample.pkpasses", "application/vnd.apple.pkpasses").s_category);

    // Clues.
    const auto o_docker = expect_mime("Dockerfile", "text/plain");
    EXPECT_TRUE(!o_docker.o_clues.empty() && "filename:dockerfile" == o_docker.o_clues[0].token());
    EXPECT_TRUE(!identify_fixture("Makefile").o_clues.empty() &&
                "filename:makefile" == identify_fixture("Makefile").o_clues[0].token());
    const auto o_script = expect_mime("sample-script", "text/x-python");
    EXPECT_TRUE(!o_script.o_clues.empty() && "shebang:python" == o_script.o_clues[0].token() &&
                "text/x-python" == o_script.o_clues[0].s_mime);
    const auto o_jar = expect_mime("sample-java-archive", "application/java-archive");
    EXPECT_EQ(std::string("package"), o_jar.s_category);
    EXPECT_TRUE(!o_jar.o_clues.empty() && "container:jar" == o_jar.o_clues[0].token());
    EXPECT_EQ(std::string("application/zip"), o_jar.o_magic.s_mime);
    const auto o_appimage_extensionless = expect_mime("sample-appimage", "application/vnd.appimage");
    EXPECT_EQ(std::string("package"), o_appimage_extensionless.s_category);
    EXPECT_TRUE(!o_appimage_extensionless.o_clues.empty() &&
                "signature:appimage" == o_appimage_extensionless.o_clues[0].token());
    EXPECT_FALSE(o_appimage_extensionless.b_has_conflict);
    const auto o_office = expect_mime(
        "sample-office-extensionless",
        "application/vnd.openxmlformats-officedocument.wordprocessingml.document");
    (void)o_office;
    const auto o_ebook = expect_mime("sample-ebook-renamed.dat", "application/epub+zip");
    (void)o_ebook;
    EXPECT_EQ(std::string("application/octet-stream"),
              expect_mime("sample-archive-renamed.bin", "application/octet-stream").s_mime);
    EXPECT_EQ(std::string("application/gzip"),
              expect_mime("sample-archive-tar-extensionless", "application/gzip").s_mime);
    const auto o_renamed_script = expect_mime("sample-script-renamed.bin", "text/x-python");
    EXPECT_TRUE(!o_renamed_script.o_clues.empty() &&
                "shebang:python" == o_renamed_script.o_clues[0].token());
    EXPECT_EQ(std::string("application/x-shellscript"),
              expect_mime("sample-shell-script", "application/x-shellscript").s_mime);
    const auto o_appimage_renamed = expect_mime("sample-appimage-renamed.bin",
                                                "application/vnd.appimage");
    EXPECT_TRUE(!o_appimage_renamed.o_clues.empty() &&
                "signature:appimage" == o_appimage_renamed.o_clues[0].token());

    // A reason names the extension, or the whole name when that is what matched.
    auto has_reason = [](const identify::identification_o &o_id, const std::string &s_text) {
        return std::find(o_id.o_reasons.begin(), o_id.o_reasons.end(), s_text) !=
               o_id.o_reasons.end();
    };
    EXPECT_TRUE(has_reason(o_png, "The name ends in .png, which means image/png."));
    const std::string s_makefile = filetype_test::temp_root() + "/Makefile";
    EXPECT_TRUE(util::write_text_file(s_makefile, "all:\n\techo\n"));
    const std::string s_name_data = filetype_test::temp_root() + "/filetype-name-data";
    EXPECT_TRUE(util::write_text_atomic(s_name_data + "/mime/globs2",
                                        "50:text/x-makefile:makefile\n"));
    const char *p_data_home = std::getenv("XDG_DATA_HOME");
    const std::string s_data_home = (nullptr == p_data_home) ? "" : p_data_home;
    ::setenv("XDG_DATA_HOME", s_name_data.c_str(), 1);
    const mime::type_index_c o_name_index = mime::type_index_c::load();
    ::setenv("XDG_DATA_HOME", s_data_home.c_str(), 1);
    const identify::identification_o o_makefile = identify::identify(s_makefile, o_name_index);
    ::unlink(s_makefile.c_str());
    EXPECT_EQ(std::string("text/x-makefile"), o_makefile.o_extension.s_mime);
    EXPECT_TRUE(has_reason(o_makefile, "The name Makefile means text/x-makefile."));

    // Broken symlink.
    const std::string s_link =
        filetype_test::temp_root() + "/filetype-broken-link-test.txt";
    const std::string s_target =
        filetype_test::temp_root() + "/filetype-nonexistent-target.txt";
    ::unlink(s_link.c_str());
    if (0 == ::symlink(s_target.c_str(), s_link.c_str())) {
        const identify::identification_o o_link = identify::identify(s_link, o_index);
        EXPECT_EQ(std::string("inode/symlink"), o_link.s_mime);
        EXPECT_EQ(std::string("link"), o_link.s_category);
        EXPECT_TRUE(o_link.b_is_symlink && !o_link.b_is_regular && !o_link.b_is_directory);
        bool b_reason = false;
        for (const std::string &s_reason : o_link.o_reasons) {
            if (std::string::npos != s_reason.find("broken") ||
                std::string::npos != s_reason.find("does not exist")) {
                b_reason = true;
            }
        }
        EXPECT_TRUE(b_reason);
        ::unlink(s_link.c_str());
    }
    if (0 != ::geteuid()) {
        const std::string s_denied_dir =
            filetype_test::temp_root() + "/filetype-denied-dir";
        const std::string s_denied_path = s_denied_dir + "/file.txt";
        if (0 == ::mkdir(s_denied_dir.c_str(), 0700) &&
            0 == ::chmod(s_denied_dir.c_str(), 0000)) {
            const identify::identification_o o_denied =
                identify::identify(s_denied_path, o_index);
            const identify::magic_result_o o_magic_denied =
                identify::magic_probe(s_denied_path, false);
            EXPECT_EQ(0, ::chmod(s_denied_dir.c_str(), 0700));
            ::rmdir(s_denied_dir.c_str());
            EXPECT_FALSE(o_denied.b_exists);
            EXPECT_EQ(std::string("Inaccessible file"), o_denied.s_description);
            EXPECT_EQ(std::string("permission denied"), o_magic_denied.s_error);
            bool b_denied_reason = false;
            for (const std::string &s_reason : o_denied.o_reasons) {
                if (std::string::npos != s_reason.find("permission denied")) {
                    b_denied_reason = true;
                }
            }
            EXPECT_TRUE(b_denied_reason);
        }
    }

    // A file without read permission is identified by its name alone.
    if (0 != ::geteuid()) {
        const std::string s_unreadable = filetype_test::temp_root() + "/filetype-unreadable";
        for (const std::string s_suffix : {"", ".txt"}) {
            const std::string s_path = s_unreadable + s_suffix;
            ::unlink(s_path.c_str());
            EXPECT_TRUE(util::write_text_file(s_path, "text\n"));
            EXPECT_EQ(0, ::chmod(s_path.c_str(), 0000));
            const identify::identification_o o_id = identify::identify(s_path, o_index);
            ::unlink(s_path.c_str());
            EXPECT_TRUE(o_id.b_exists);
            EXPECT_EQ(std::string(""), o_id.o_magic.s_mime);
            EXPECT_EQ(std::string("permission denied"), o_id.o_magic.s_error);
            EXPECT_EQ(std::string(s_suffix.empty() ? "application/octet-stream" : "text/plain"),
                      o_id.s_mime);
            EXPECT_EQ(std::string(s_suffix.empty() ? "fallback" : "name"), o_id.s_source);
        }
    }

    // A message from the file utility is an error, not a type.
    const std::string s_fake_bin = filetype_test::temp_root() + "/filetype-fake-bin";
    const std::string s_fake_file = s_fake_bin + "/file";
    ::mkdir(s_fake_bin.c_str(), 0700);
    EXPECT_TRUE(util::write_text_file(
        s_fake_file, "#!/bin/sh\necho 'cannot open: Input/output error'\n"));
    EXPECT_EQ(0, ::chmod(s_fake_file.c_str(), 0700));
    const char *p_path = std::getenv("PATH");
    const std::string s_old_path = (nullptr == p_path) ? "" : p_path;
    ::setenv("PATH", s_fake_bin.c_str(), 1);
    const identify::identification_o o_message = identify_fixture("sample.png");
    ::setenv("PATH", s_old_path.c_str(), 1);
    ::unlink(s_fake_file.c_str());
    ::rmdir(s_fake_bin.c_str());
    EXPECT_EQ(std::string("image/png"), o_message.s_mime);
    EXPECT_EQ(std::string("name"), o_message.s_source);
    EXPECT_EQ(std::string(""), o_message.o_magic.s_mime);
    EXPECT_EQ(std::string("cannot open: Input/output error"), o_message.o_magic.s_error);

    // Special files are reported without probing their contents.
    const std::string s_fifo = filetype_test::temp_root() + "/filetype-fifo-test";
    ::unlink(s_fifo.c_str());
    if (0 == ::mkfifo(s_fifo.c_str(), 0600)) {
        const identify::identification_o o_fifo = identify::identify(s_fifo, o_index);
        EXPECT_EQ(std::string("inode/fifo"), o_fifo.s_mime);
        EXPECT_EQ(std::string("special"), o_fifo.s_category);
        EXPECT_EQ(std::string("filesystem"), o_fifo.s_source);
        EXPECT_TRUE(o_fifo.b_exists && !o_fifo.b_is_regular);
        ::unlink(s_fifo.c_str());
    }
    return filetype_test::finish("identifier-test");
}
