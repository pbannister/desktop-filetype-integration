#include "mime/mime_index.h"
#include "test_harness.h"
#include "util/text.h"

#include <algorithm>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

using namespace filetype::mime;

namespace {

std::string make_temp_directory() {
    return filetype_test::make_temp_directory("filetype-mime-test");
}

void write(const std::string &s_path, const std::string &s_text) {
    filetype::util::write_text_atomic(s_path, s_text);
}

}  // namespace

int main() {
    const std::string s_base = make_temp_directory();
    EXPECT_FALSE(s_base.empty());
    EXPECT_TRUE(is_valid_mime("application/pdf"));
    EXPECT_FALSE(is_valid_mime("application//pdf"));
    EXPECT_FALSE(is_valid_mime("application/vnd/pdf"));
    const std::string s_first = s_base + "/first";
    const std::string s_second = s_base + "/second";
    write(s_first + "/globs2",
          "50:image/png:*.png\n"
          "50:application/x-compressed-tar:*.tar.gz\n"
          "50:application/gzip:*.gz\n"
          "50:application/x-custom-format:*.custom\n"
          "60:application/x-custom-format:*.CUSTOM2:cs\n"
          "-1:application/x-negative:*.neg\n"
          "+50:application/x-plusweight:*.plus\n"
          "-0:application/x-negzero:*.negzero\n"
          "101:application/x-highweight:*.high\n");
    write(s_second + "/globs2", "80:image/png:*.png\n50:image/jpeg:*.jpg\n");
    write(s_first + "/aliases",
          "text/x-php application/x-php\napplication/x-pdf application/pdf\n");
    write(s_first + "/subclasses",
          "application/x-compressed-tar application/gzip\n"
          "text/x-python text/plain\n"
          "text/x-python application/x-executable\n"
          "application/vnd.apple.pkpass application/zip\n"
          "application/vnd.appimage application/x-executable\n");
    write(s_first + "/mime.types",
          "application/pdf pdf\n"
          "application/x-custom-format custom\n");
    write(s_first + "/packages/test.xml",
          "<?xml version=\"1.0\"?>\n"
          "<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
          "  <mime-type-extra type=\"application/x-bogus\">\n"
          "    <comment>Not a MIME type</comment>\n"
          "  </mime-type-extra>\n"
          "  <!-- <mime-type type=\"application/x-commented\">\n"
          "    <comment>Ignored</comment>\n"
          "  </mime-type> -->\n"
          "  <mime-type type=\"image/png\">\n"
          "    <comment>PNG image</comment>\n"
          "    <icon name=\"image-png\"/>\n"
          "  </mime-type>\n"
          "  <mime-type type=\"application/vnd.apple.pkpass\">\n"
          "    <comment>Apple Wallet pass</comment>\n"
          "    <sub-class-of type=\"application/zip\"/>\n"
          "    <glob pattern=\"*.pkpass\"/>\n"
          "  </mime-type>\n"
          "  <mime-type type=\"application/pdf\">\n"
          "    <comment>PDF document</comment>\n"
          "  </mime-type>\n"
          "  <mime-type comment=\"a > b\" type=\"application/x-gt\">\n"
          "    <comment>Greater-than attribute</comment>\n"
          "    <glob pattern=\"*.gtx\" weight=\"80x\"/>\n"
          "    <glob pattern=\"*.gty\" weight=\"80\"/>\n"
          "  </mime-type>\n"
          "  <mime-type type=\"application/vnd.appimage\">\n"
          "    <comment>AppImage application bundle</comment>\n"
          "    <sub-class-of type=\"application/x-executable\"/>\n"
          "    <glob pattern=\"*.appimage\"/>\n"
          "  </mime-type>\n"
          "</mime-info>\n");

    // Add a nested package directory so the fixture parser sees the same tree
    // shape the sandbox uses.
    ::mkdir((s_first + "/packages").c_str(), 0755);
    const type_index_c o_index =
        type_index_c::load_from({s_first, s_second}, {s_first + "/mime.types"});
    EXPECT_TRUE(o_index.type_count() >= 8u);
    EXPECT_TRUE(o_index.types().count("application/x-bogus") == 0);
    EXPECT_TRUE(o_index.types().count("application/x-commented") == 0);
    EXPECT_EQ(std::string("Greater-than attribute"),
              o_index.description("application/x-gt"));
    const auto o_gtx = o_index.lookup_extension("file.gtx");
    EXPECT_FALSE(o_gtx.empty());
    if (!o_gtx.empty()) {
        EXPECT_EQ(50, o_gtx[0].i_weight);
    }
    const auto o_gty = o_index.lookup_extension("file.gty");
    EXPECT_FALSE(o_gty.empty());
    if (!o_gty.empty()) {
        EXPECT_EQ(80, o_gty[0].i_weight);
    }
    const auto o_png = o_index.lookup_extension("photo.png");
    EXPECT_FALSE(o_png.empty());
    if (!o_png.empty()) {
        EXPECT_EQ(std::string("image/png"), o_png[0].s_mime);
        EXPECT_TRUE(50 == o_png[0].i_weight);
    }
    EXPECT_EQ(std::string("image/png"), o_index.lookup_extension("photo.PNG")[0].s_mime);
    EXPECT_EQ(std::string("application/x-compressed-tar"),
              o_index.lookup_extension("archive.tar.gz")[0].s_mime);
    EXPECT_EQ(std::string("*.tar.gz"), o_index.lookup_extension("archive.tar.gz")[0].s_pattern);
    EXPECT_EQ(std::string("application/gzip"), o_index.lookup_extension("archive.gz")[0].s_mime);
    EXPECT_TRUE(o_index.lookup_extension("notes.unknown").empty());
    EXPECT_TRUE(o_index.lookup_extension(".bashrc").empty());
    EXPECT_TRUE(o_index.lookup_extension("file.neg").empty());
    EXPECT_TRUE(o_index.lookup_extension("file.plus").empty());
    EXPECT_TRUE(o_index.lookup_extension("file.negzero").empty());
    EXPECT_TRUE(o_index.lookup_extension("file.high").empty());
    EXPECT_TRUE(std::find(o_index.extensions_for("application/x-compressed-tar").begin(),
                          o_index.extensions_for("application/x-compressed-tar").end(),
                          "tar.gz") != o_index.extensions_for("application/x-compressed-tar").end());
    glob_match_o o_custom;
    EXPECT_TRUE(o_index.lookup_extension_name(".custom", o_custom));
    EXPECT_EQ(std::string("application/x-custom-format"), o_custom.s_mime);
    EXPECT_EQ(std::string("application/pdf"), o_index.canonical("application/x-pdf"));
    const auto o_aliases = o_index.aliases_for("application/pdf");
    EXPECT_TRUE(std::find(o_aliases.begin(), o_aliases.end(), "application/x-pdf") != o_aliases.end());
    const auto o_pkpass_ancestors = o_index.ancestors("application/vnd.apple.pkpass");
    EXPECT_TRUE(std::find(o_pkpass_ancestors.begin(), o_pkpass_ancestors.end(),
                          "application/zip") != o_pkpass_ancestors.end());
    const auto o_python_family = o_index.handler_family("text/x-python");
    EXPECT_TRUE(std::find(o_python_family.begin(), o_python_family.end(),
                          "application/x-executable") == o_python_family.end());
    EXPECT_TRUE(std::find(o_python_family.begin(), o_python_family.end(), "text/plain") !=
                o_python_family.end());
    EXPECT_EQ(std::string("PNG image"), o_index.description("image/png"));
    EXPECT_EQ(std::string("image-png"), o_index.icon("image/png"));
    EXPECT_EQ(std::string("text-x-script"), o_index.generic_icon("text/x-python"));
    EXPECT_EQ(std::string("image"), o_index.category("image/png"));
    EXPECT_EQ(std::string("code"), o_index.category("text/x-python"));
    EXPECT_EQ(std::string("text"), o_index.category("text/markdown"));
    EXPECT_EQ(std::string("document"), o_index.category("application/pdf"));
    EXPECT_EQ(std::string("archive"), o_index.category("application/x-compressed-tar"));
    EXPECT_EQ(std::string("data"), o_index.category("application/x-custom-format"));

    EXPECT_EQ(std::string("image"), category_of("image/png"));
    EXPECT_EQ(std::string("package"), category_of("application/vnd.appimage"));
    EXPECT_EQ(std::string("code"), category_of("application/x-php"));
    EXPECT_EQ(std::string("ai"), category_of("application/x-gguf"));
    EXPECT_EQ(std::string("executable"), category_of("application/x-elf"));
    EXPECT_EQ(std::string("executable"), category_of("application/vnd.microsoft.portable-executable"));
    EXPECT_EQ(std::string("executable"), category_of("application/wasm"));
    EXPECT_EQ(std::string("document"), category_of("application/vnd.sun.xml.writer"));
    EXPECT_EQ(std::string("spreadsheet"), category_of("application/vnd.sun.xml.calc"));
    EXPECT_EQ(std::string("presentation"), category_of("application/vnd.sun.xml.impress"));
    EXPECT_EQ(std::string("presentation"), category_of("application/vnd.apple.keynote"));
    EXPECT_EQ(std::string("drawing"), category_of("application/vnd.sun.xml.draw"));
    EXPECT_EQ(std::string("drawing"), category_of("application/vnd.ms-visio.drawing.main+xml"));
    EXPECT_EQ(std::string("code"), category_of("application/x-ipynb+json"));
    EXPECT_EQ(std::string("AppImage application bundle"),
              o_index.description("application/vnd.appimage"));
    EXPECT_EQ(std::string("package"), o_index.category("application/vnd.appimage"));
    const auto o_appimage_ancestors = o_index.ancestors("application/vnd.appimage");
    EXPECT_TRUE(std::find(o_appimage_ancestors.begin(), o_appimage_ancestors.end(),
                          "application/x-executable") != o_appimage_ancestors.end());

    // Alias chains work for canonical and non-canonical inputs.
    type_index_c o_chain;
    o_chain.test_set_aliases({{"a/x", "b/x"}, {"b/x", "c/x"}});
    EXPECT_EQ(std::string("c/x"), o_chain.canonical("a/x"));
    EXPECT_EQ(std::string("a/x,b/x"), filetype::util::join(o_chain.aliases_for("c/x"), ","));
    EXPECT_EQ(std::string("a/x,b/x"), filetype::util::join(o_chain.aliases_for("b/x"), ","));
    EXPECT_EQ(std::string("a/x,b/x"), filetype::util::join(o_chain.aliases_for("a/x"), ","));
    return filetype_test::finish("mime-index-test");
}
