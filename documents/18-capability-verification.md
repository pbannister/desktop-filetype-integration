# PDF capability verification plan

The first milestone is to explain why a user can choose Poppler to extract text and show how a maintainer checked the result.
This plan covers episodes E–G and L of [evidence-based capability discovery](17-capability-discovery.md).
The [work list](../TODO.md#evidence-based-capability-discovery) records progress.
All procedures, counts and acceptance targets below describe proposed work.

## E. Build independent fixtures and expectations

Use small, deterministic, project-owned PDFs with known contents.
Keep source fixtures under `dataflow.in/capability-fixtures/` and independent expectations under `dataflow.in/capability-expectations/`.
Give each fixture a stable ID, revision, origin, construction notes and expected properties.
Record permitted differences, such as whitespace or rendering tolerances, before running a check.

| Proposed fixture ID | Independent expectation |
|---|---|
| `pdf-selectable-text` | Known words and reading order on one page |
| `pdf-multiple-pages` | Three pages with distinct text and visual markers in order 1, 2, 3 |
| `pdf-scanned-page` | Printed words in a known image with no text layer |
| `pdf-mixed-content` | One text page and one scanned page, identified separately |
| `pdf-embedded-images` | Known number of embedded images, dimensions and representative pixels |
| `pdf-vector-graphics` | Shapes with known positions, sizes and colors |
| `pdf-rotated-pages` | Distinct page orientations and expected displayed dimensions |
| `pdf-document-properties` | Known title, author, page size and page count |
| `pdf-annotations` | Known note text, page and location |
| `pdf-form` | Known field names, types and initial values |
| `pdf-unicode` | Known text from several writing systems and explicit normalization expectations |

Derive expectations from fixture construction or independent inspection.
Avoid using a tool to generate the expected output for its own check.
For OCR, prepare the transcription independently and define the comparison method and threshold before evaluating results.

## Run a verification case

1. Resolve the claim key, fixture revision, procedure and independent expectations.
2. Check the required tools and components individually.
3. Record the installed versions, platform, package source and relevant options.
4. Copy the fixture into an isolated test directory and retain an unchanged reference.
5. Run the operation offline with time, memory and output limits.
6. Compare the output with the expected properties and check the original byte for byte.
7. Record the outcome, observed differences, scope and limitations.
8. Review the result before publishing any evidence.

Portable tests cover parsing, validation, assessment and recorded adapter responses.
Tool-gated checks use the repository's standard skip message when a prerequisite is missing.
The evidence report records `unavailable` for that operation and excludes it from the passing count.
Keep graphical checks that require a human separate from the unattended suite.

Each automated test uses its own `tests.out/<test-name>/` workspace, including isolated home and desktop settings.
Retain failed outputs for diagnosis and clean successful workspaces.
A separate maintainer reporting step can generate review candidates under `dataflow.out/capability-results/`.
Reviewers select the observations suitable for the published evidence file.

**Acceptance:** Can a second maintainer reproduce a result, diagnose a failure and tell a skipped check from a failed operation?

## F. Verify each Poppler utility separately

| Action | Utility | Fixture | Passing observation |
|---|---|---|---|
| `extract-text` | `pdftotext` | `pdf-selectable-text` | The output has the expected words in order after agreed whitespace normalization. |
| `extract-images` | `pdfimages` | `pdf-embedded-images` | Image count, dimensions and representative pixels match the source images. |
| `inspect-properties` | `pdfinfo` | `pdf-document-properties` | Title, author, page count and page size match the manifest. |
| `render-pages` | `pdftoppm` | `pdf-multiple-pages` | Each page produces an image with the expected dimensions and distinct visual marker. |

Repeat text extraction with `pdf-scanned-page` to demonstrate the limit of direct extraction.
An empty result on that fixture is consistent with the absence of a text layer.
Repeat with `pdf-mixed-content` to check that one successful page cannot establish complete extraction.

**Acceptance:** Can a maintainer verify text extraction when `pdfimages` is absent and see the separate result for image extraction?

## G. Extend verification to three more operations

| Application | Action | Check |
|---|---|---|
| Ghostscript | `render-pages` | Compare page count, dimensions and representative marks with the fixture manifest. |
| QPDF | `inspect-structure` | Compare reported structure with known page relationships and object properties. |
| OCRmyPDF | `recognize-text` | Extract the new text layer independently and compare it with the transcription using the predefined threshold. |

Record renderer settings, available fonts, OCR language data and other conditions that affect reproducibility.
Report measured variation and include the comparison threshold in the review record.
A successful launch or a newly created output file alone cannot establish success.

### Verify graphical actions manually

Record the application version, environment, fixture, steps, output, independent check and observations for each procedure.
Use a separate output file and confirm the original is unchanged.

| Application | Proposed procedure | Acceptance question |
|---|---|---|
| PDF Arranger | Move page 3 before page 1 in `pdf-multiple-pages` and save a copy. | Does independent inspection show all content in order 3, 1, 2? |
| Okular | Highlight a known passage and add a note to `pdf-selectable-text`, then save a copy. | Can another viewer find both annotations on the expected passage? |
| Xournal++ | Write over a known page marker and export the annotated PDF. | Does the exported copy show the mark in position while preserving the page content? |
| Inkscape | Import `pdf-vector-graphics`, change one shape and export a copy. | Did the intended shape change while the other shapes retained their positions and colors? |

**Acceptance:** Can a reviewer distinguish a successful operation, a partial result and a missing prerequisite using the recorded evidence alone?

## K. Check the GTK chooser

Extend `tests/80-gtk-chooser.sh` and the self-test in `sources/tools/gtk_chooser.cpp` for the [proposed chooser changes](17-capability-discovery.md#k-present-a-decision-the-user-can-check).
Use the virtual display, sandboxed application inventory and fake installer already used by the test.
Supply fixed evidence and component observations so the results are independent of the host.

| Step | Exercise | Expected result |
|---|---|---|
| K1 | Expand both annotation and text recognition for `sample.pdf`, search for `notes`, then enter an unmatched term. | Only annotation matches `notes`; **Clear search** restores both expanded tasks. |
| K1 | Open `sample.png` with no recorded actions. | The four standard tabs remain usable and no task search appears. |
| K2 | Compare two annotators and simulate an installed tool with a missing component. | The rows identify the import step, any known loss and the missing component before the user acts. |
| K3 | Expand evidence for a sampled PDF with network access disabled and record attempted link checks. | The details name the sampled pages and distinguish tested and local versions; no link check starts. |
| K3 | Repeat with missing evidence and then with confirmed lack of support. | The two explanations differ and closing details returns focus to the same tool’s **Show evidence** control. |
| K4 | Install from a filtered task and reorder the refreshed rows. | The same task stays expanded, the filter remains and focus follows the tool. |
| K4 | Simulate a failed install, a disappearing tool and a successful install from **Relevant** separately. | The user can retry, focus returns to the task heading, or **Installed** selects the new tool, respectively. |

### Review with a keyboard and screen reader

1. Narrow the chooser to 640 pixels and double the text size.
2. Use the keyboard to find **Add notes or highlights**, compare both tools and inspect their evidence.
3. Check that the screen reader announces the task, application, control name and expanded state.
4. Return to the search field using the keyboard.

Record the display settings, focus order and any clipped text, unreachable controls or missing announcements.
Check that the import warning remains readable without relying on color or a tooltip.
Report this manual review separately from the automated test results.

**Acceptance:** Can a reviewer explain the choice offline and resume the same comparison after an install using only the keyboard?

## Measure recommendation quality

Draft and run the baseline before episode J changes ranking.
Repeat the same scenarios in episode L with the fixture revisions, application inventory, catalog revision and environment held constant.
Define acceptable outcomes independently of the current ranking and allow several equally suitable tools.

| Scenario family | Expected behavior |
|---|---|
| Text, scanned and mixed PDFs | Distinguish direct extraction from OCR and explain sampled or incomplete coverage. |
| Embedded images and whole pages | Recommend extraction or rendering according to the requested output. |
| Single and multiple pages | Explain when page rearrangement is useful. |
| Reading, annotation and graphics editing | Distinguish direct support, import steps and potential losses. |
| Missing binary, backend or language data | Name the missing component and avoid claiming readiness. |
| Version change or conflicting reports | Explain the evidence scope and preserve uncertainty. |
| No recorded capability | Show an honest gap and retain access to ordinary applications. |

Record the goal, input, conditions, suitable and unsuitable outcomes, expected explanation and observed top three for every scenario.
Report suitable first results, suitable top-three results, unsuitable tools ranked above suitable ones, unmet goals and missing explanations.
Show counts and denominators, including cases with no suitable recommendation.
Report evidence coverage separately from operation success and recommendation quality.

### Proposed pilot targets

| Measure | Target |
|---|---|
| Existing PDF claims reviewed | 25 of 25, including unresolved claims |
| Documented claims with traceable references | 100% |
| Independently described fixtures | At least 10 |
| Automated verification scenarios | At least 7 |
| Repeatable graphical procedures | At least 4 |
| Recommendation scenarios | At least 20 |
| Action-specific recommendations with understandable reasons | 100% |
| Orphaned evidence references or unsupported test badges | 0 |
| Unknown results reported as failures | 0 |
| User files modified or network requests made during ordinary discovery | 0 |

**Acceptance:** Can a reviewer identify which user goals improved or regressed and trace each change to evidence, availability or ranking?
