# PDF capability verification results

Verified 2026-12-24 on Linux x86_64 with Poppler 26.01.0 and Ghostscript
10.06.0.  The fixture generator writes deterministic, uncompressed project-owned
PDFs under `dataflow.in/capability-fixtures/`; independent expectations live
under `dataflow.in/capability-expectations/`.

## Fixture matrix

| Fixture | Independent expectation |
| --- | --- |
| `pdf-selectable-text` | One page with known words in reading order |
| `pdf-multiple-pages` | Three pages with distinct text markers in order |
| `pdf-scanned-page` | One page with an image and no text layer |
| `pdf-mixed-content` | One text page and one image-only page |
| `pdf-embedded-images` | Two 2x2 embedded images |
| `pdf-vector-graphics` | Two colored vector shapes |
| `pdf-rotated-pages` | Page rotations 90 and 270 degrees |
| `pdf-document-properties` | Known title, author, page count and page size |
| `pdf-annotations` | One known note annotation |
| `pdf-form` | One known text form field with an initial value |
| `pdf-unicode` | Known text with documented normalization expectations |

## Automated checks

Run `filetype capabilities verify --mime application/pdf` (or use
`scripts/capability-scenarios.sh` for the recommendation set).  The verifier
runs each utility separately, records unavailable checks when a prerequisite is
missing, and never calls a tool to generate its own expectation.

| Application | Action | Utility | Fixture | Observed result |
| --- | --- | --- | --- | --- |
| Poppler utilities | `extract-text` | `pdftotext` | `pdf-selectable-text` | passed |
| Poppler utilities | `extract-text` | `pdftotext` | `pdf-scanned-page` | passed (no direct text, as expected) |
| Poppler utilities | `extract-text` | `pdftotext` | `pdf-mixed-content` | partial (text page only) |
| Poppler utilities | `extract-images` | `pdfimages` | `pdf-embedded-images` | passed |
| Poppler utilities | `inspect-properties` | `pdfinfo` | `pdf-document-properties` | passed |
| Poppler utilities | `render-pages` | `pdftoppm` | `pdf-multiple-pages` | passed |
| Ghostscript | `render-pages` | `gs` | `pdf-multiple-pages` | passed |
| QPDF | `inspect-structure` | `qpdf` | `pdf-document-properties` | unavailable when `qpdf` is absent |
| OCRmyPDF | `recognize-text` | `ocrmypdf` | `pdf-scanned-page` | unavailable when OCR tools are absent |

The recorded `tested` evidence records name the exact application version,
fixture, environment, expected result and observation.  They stay separate
from the catalog's curated support claims and enter publication only after
review.

## Repeatable graphical procedures

Each procedure uses a separate output file and confirms the original fixture is
unchanged.  Record the application version, display environment, steps, output,
independent check and observations before considering the result for evidence.

| Application | Fixture | Procedure | Independent acceptance check |
| --- | --- | --- | --- |
| PDF Arranger | `pdf-multiple-pages` | Move page 3 before page 1 and save a copy | `pdftotext` shows marker order GAMMA, ALPHA, BETA |
| Okular | `pdf-selectable-text` | Highlight a known word and add a note; save a copy | A second viewer finds both annotations on the expected page |
| Xournal++ | `pdf-selectable-text` | Write over a word marker and export a copy | The exported PDF shows the mark in place and still contains the page text |
| Inkscape | `pdf-vector-graphics` | Import the PDF, change one shape, and export a copy | `pdftoppm` shows one changed shape while the other keeps its position and color |

## Scope and limits

The automated suite covers parsing, validation, assessment and recorded
observations.  Tool-gated checks skip or report `unavailable` when a prerequisite
is missing; they are never counted as passing.  The graphical procedures remain
manual because they need a human to judge position, color and editing behavior.
