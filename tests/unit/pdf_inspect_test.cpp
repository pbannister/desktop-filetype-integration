#include "inspect/pdf_inspector.h"
#include "test_harness.h"

#include <string>

using namespace filetype;

int main() {
    const inspect::inspection_o o_text =
        inspect::inspect_pdf("dataflow.in/capability-fixtures/pdf-selectable-text.pdf");
    EXPECT_TRUE(o_text.b_ok);
    EXPECT_EQ(1, o_text.i_pages);
    EXPECT_EQ(std::string("present"), o_text.s_text_layer);
    EXPECT_EQ(std::string("Selectable Text Sample"), o_text.s_title);
    EXPECT_EQ(0, o_text.i_images);

    const inspect::inspection_o o_scan =
        inspect::inspect_pdf("dataflow.in/capability-fixtures/pdf-scanned-page.pdf");
    EXPECT_TRUE(o_scan.b_ok);
    EXPECT_EQ(std::string("absent"), o_scan.s_text_layer);
    EXPECT_TRUE(o_scan.b_has_embedded_images);

    const inspect::inspection_o o_mixed =
        inspect::inspect_pdf("dataflow.in/capability-fixtures/pdf-mixed-content.pdf");
    EXPECT_TRUE(o_mixed.b_ok);
    EXPECT_EQ(std::string("mixed"), o_mixed.s_text_layer);
    EXPECT_EQ(2, o_mixed.i_pages);
    EXPECT_EQ(1, o_mixed.i_text_pages);

    const inspect::inspection_o o_partial = inspect::inspect_pdf(
        "dataflow.in/capability-fixtures/pdf-multiple-pages.pdf", 1,
        inspect::PDF_INSPECT_DEFAULT_MAX_BYTES);
    EXPECT_TRUE(o_partial.b_ok);
    EXPECT_EQ(3, o_partial.i_pages);
    EXPECT_EQ(1, o_partial.i_sampled_pages);
    EXPECT_EQ(std::string("partial"), o_partial.s_status);
    EXPECT_TRUE(o_partial.b_limit_reached);

    const inspect::inspection_o o_rotated =
        inspect::inspect_pdf("dataflow.in/capability-fixtures/pdf-rotated-pages.pdf");
    EXPECT_EQ(2u, o_rotated.o_rotations.size());
    if (2u == o_rotated.o_rotations.size()) {
        EXPECT_EQ(90, o_rotated.o_rotations[0]);
        EXPECT_EQ(270, o_rotated.o_rotations[1]);
    }
    EXPECT_TRUE(o_rotated.to_json().is_object());
    return filetype_test::finish("pdf-inspect-test");
}
