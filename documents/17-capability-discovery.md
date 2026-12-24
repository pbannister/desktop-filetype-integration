# Evidence-based capability discovery

Help a user choose a tool for a specific task by explaining what it can do, what it requires and how we know.
Start with PDF text extraction and follow the evidence from the source to the recommendation.

The [open work](../TODO.md#evidence-based-capability-discovery) tracks delivery.
The [PDF verification plan](18-capability-verification.md) defines the proposed checks and targets.
Everything below the baseline is a proposal.

## What works today

The [application catalog](../sources/data/application-catalog.json) contains 210 applications, including 17 with 25 curated PDF capabilities covering 15 actions (verified 2026-12-24).
The existing chooser groups tools under **What can I do?** and distinguishes native support from import.
Try the same comparison from the command line:

```sh
filetype apps --actions --mime application/pdf
filetype apps --action extract-text --mime application/pdf --json
```

The catalog capability carries a claim label, and the 25 PDF capabilities still use `curated`.
The validator also reads [capability-evidence.json](../sources/data/capability-evidence.json), which links evidence records to a claim key.
The application has no test result for the selected file or installed software version simply because a catalog entry matches.

## Keep four kinds of information separate

| Information | Question it answers | Example |
|---|---|---|
| Published claim | What does the application offer? | The manual describes text extraction. |
| Verification result | What worked under recorded conditions? | A particular build extracted the expected words from a fixture. |
| Local observation | What is available here? | The machine has `pdftotext` but lacks `pdfimages`. |
| File observation | What makes sense for this file? | The sampled pages have selectable text. |

The assessment combines these inputs for a single action.
The chooser, command line and JSON output should share that assessment and its reasons.
Keep local observations on the device and publish only reviewed evidence from controlled inputs.

## A. Link evidence to a specific claim

Use the existing application ID, exact MIME type and action ID as the claim key.
For example, `(poppler-utils, application/pdf, extract-text)` identifies one operation.
Give each evidence record its own stable ID so several sources and test runs can support or challenge the same claim.

| Classification | What the source establishes |
|---|---|
| `tested` | A recorded procedure produced an observable result under specified conditions. |
| `documented` | An authoritative manual or release note explicitly describes the operation. |
| `advertised` | Metadata declares support within the scope of that declaration. |
| `curated` | A maintainer assessed the operation. |
| `inferred` | Indirect information suggests a capability that needs review. |
| `unknown` | The available information cannot establish support. |

Store the outcome separately: `passed`, `partial`, `failed`, `unavailable`, `untested` or `inconclusive`.
Missing dependencies mean `unavailable`.
An incomplete check may be `inconclusive`.
Neither outcome establishes that the application lacks a feature.

The shipped file is `sources/data/capability-evidence.json`, and `filetype catalog validate` checks it with the catalog.
The root object has `schema: 1` and a `records` array.
Each record has these fields:

| Scope | Fields |
|---|---|
| All records | `id`, `claim` (`application`, `mime`, `action`), `classification`, `summary`, `versions`, `conditions`, `dependencies`, `limitations` |
| Documentation | `documentation`: `publisher`, `title`, `url` or `reference`, `section`, optional `source_version` |
| Verification | `verification`: `procedure`, `fixture`, `software_version`, `environment`, `date`, `expected`, `observation`, `outcome`, `diagnostics` |
| Review | `review`: `status`, `date`, `unresolved_discrepancies`, `supersedes` |

A review status is `reviewed`, `pending`, `disputed`, or `superseded`.
The validator preserves old curated claims when no separate record exists.
It rejects duplicate record IDs, orphaned claims, invalid outcomes, unknown classifications or review statuses, and missing record fields.
A claim with any other label needs a reviewed record of the same classification, and `tested` needs a reviewed passing verification result.
A failed, pending, unavailable, or inconclusive result stays visible without producing a test badge.
The record list can hold contradictory results. Each result keeps its own versions, conditions, and dates.

**Acceptance:** Can a reviewer trace two independent sources to one action and reject a fabricated test badge without breaking existing catalogs?

## B. Give each action a stable meaning

An intent describes a broad goal such as **Extract**.
An action identifies a specific result such as `extract-images`.
A capability connects that action to one application and format.

The action vocabulary lives in `sources/data/capability-actions.json`.
The root object lists the seven intents and the 15 PDF action identifiers.
Each action record has these fields:

| Field | Meaning |
|---|---|
| `id` | Stable action identifier used by capability claims and evidence records |
| `label` | Display label shown in the chooser and command line |
| `intents` | Broad intents served by the action |
| `input_conditions` | Conditions the input must satisfy |
| `outputs` | Expected result of the action |
| `dependencies` | Components the operation needs |
| `conversion_losses` | Information that the operation can lose |
| `produces_separate_output` | Whether the operation writes a separate output |

The validator rejects duplicate action or intent IDs, unknown intent references, unknown capability action references, and missing action fields.
A capability claim references an action by ID and inherits its display label.
Actions are independent of format, so another compatible format can reuse an action such as `extract-text`.
Support mode remains on the capability claim and separate from evidence strength.

**Acceptance:** Can the vocabulary distinguish extracting an embedded image from rendering an entire page and reuse an action across compatible formats?

## C–D. Research and report evidence

Review all 25 pilot claims against official manuals, format tables, release notes and maintainer statements.
Record a precise reference for each documented operation.
A homepage is a starting point; a MIME registration only establishes an advertised association.

Keep research explicit and separate from normal builds and chooser use.
Assisted research may propose candidate records with source references, applicable versions and limitations.
A reviewer checks each source and resolves or flags disagreements before publication.
Leave unresolved claims visible with their actual evidence classification.

Report evidence by application, MIME type and action in text and JSON.
Count distinct claims separately from supporting records because evidence categories can overlap.
Flag missing references, conflicting results, version mismatches and overdue reviews.
Agree on review intervals before marking records overdue.
Preserve previous results when a newer release needs review.

**Acceptance:** Can a reviewer locate every supporting passage and reconcile the offline coverage report with the catalog, including unresolved claims?

## E–G. Establish reproducible verification

Use the [fixture matrix and procedures](18-capability-verification.md) to verify the four Poppler operations independently.
Then add Ghostscript rendering, QPDF inspection, optical character recognition (OCR) and graphical procedures.
Generated results enter review before they become published evidence.

**Acceptance:** Can another maintainer reproduce a result and identify the exact application version, fixture and independent check?

## H. Discover local capabilities

Start with desktop entries, AppStream, package metadata and individual executables.
Look for available plugins, import filters, codecs, recognition languages and other required components where relevant.
Check each utility separately, including utilities distributed in the same package.

Use reviewed adapters with fixed information queries, bounded time and output, and parsers tested against representative responses.
Catalog data cannot supply executable commands.
Cache observations by installation identity, version and relevant dependencies.
Invalidate them on removal, update or component changes, including changes to packaging or sandbox access.
When discovery is unavailable, keep the chooser usable and report what remains unknown.

**Acceptance:** Can the system tell which Poppler actions are available if only one utility is installed, then update the result after its removal?

## I. Inspect the selected file locally

Begin with PDF page count, text, page images, embedded images, forms, annotations, orientation and document properties.
Record `present`, `absent`, `unknown`, `not examined` or `incomplete` with the scope of the observation.
Show sampled page counts where applicable.
An empty text sample cannot establish that every page lacks text.

Bound memory, time, input size and page count, and keep expensive analysis optional and cancellable.
Keep file analysis read-only and offline, isolate parsers and never execute embedded content.
Exclude user files, extracted text and private paths from published evidence and persistent diagnostics.

**Acceptance:** Can the inspector distinguish text, scans and mixed documents while remaining responsive and reporting partial work honestly?

## J. Explain suitability for the current task

Capture the [benchmark baseline](18-capability-verification.md#measure-recommendation-quality) before changing ranking.

1. Match the requested action and format against the available evidence.
2. Evaluate file conditions and record missing prerequisites or uncertain observations.
3. Compare applicable evidence, version compatibility, support mode, conversion losses and convenience.
4. Group tools as ready to use, available to install, requiring components or other possibilities.
5. Use existing scope, usefulness, maturity and popularity to distinguish otherwise comparable tools.

Keep the usual opening behavior and desktop default when the user has no specific task.
Avoid rewarding an application for unrelated features.
For example, a focused page arranger may be the best choice for reordering pages.

**Acceptance:** Does the same PDF lead to different, understandable recommendations for text extraction, annotation and page rearrangement?

## K. Present a decision the user can check

The proposed changes follow a user from finding a task to choosing a tool and returning after installation.
K1 can use the existing catalog while J is in progress.
K2 and K3 need the shared assessment from J.

### K1. Find a task

Keep **Installed** and the desktop default available for users who just want to open the file.
On **What can I do?**, add a **Find a task** field above the task list.
Filter task labels as the user types and retain expanded tasks when the filter clears.
If nothing matches, offer **Clear search** and keep the other tabs available.
For a format without recorded actions, keep the existing four tabs.

### K2. Compare tools for one task

Use the same reading order for every tool under an expanded task:

1. Name the application, its interface and whether it is installed.
2. Explain why it suits this file or what prevents the task.
3. Show any required component, import step or potential loss beside the action.

For **Add notes or highlights**, let users see which tool imports the PDF before they choose **Open**.
Keep the explanation that **Open** starts the application and leaves the task to the user.
An installed application may still lack a component for the chosen task.
Describe partial support, unknown support and confirmed lack of support in words.

### K3. Check the evidence offline

Add **Show evidence** to each task row for an application.
Expand the details in place so the user can compare two tools without switching tabs.
Show the source, tested operation, verification date and tested version alongside any version detected locally.
Identify missing observations and limit conclusions to the pages examined.
Keep **Why** for file identification and **About** for external links.

For example, a sampled document might produce this explanation:

> The first three pages appear to contain scans.
> No selectable text was found on those pages.
> OCRmyPDF can add a searchable text layer.
> Review the recognized text for errors.

### K4. Resume the comparison after installation

Today, a successful installation switches to **Installed**.
For installs started from **What can I do?**, return to that tab when the dialog closes.
Keep the filter and expanded tasks, then focus the updated tool within its task.
Track the task and application by stable identifiers so changes in labels or ranking cannot move focus to another tool.
If the tool disappears, focus its task heading and explain the change.
If installation fails, keep the comparison available and offer the install action again.
Preserve the existing success path for installs started from **Relevant**.

Apply the [chooser checks](18-capability-verification.md#k-check-the-gtk-chooser) as each change lands.

**Acceptance:** Can a user choose between annotators, understand an import requirement and inspect the evidence without visiting a website?

## Proposed interfaces and ownership

The following commands are design candidates pending implementation:

| Proposed command | Purpose |
|---|---|
| `filetype catalog research --missing-evidence` | Collect candidates for review during explicit research. |
| `filetype catalog evidence poppler-utils --action extract-text` | Inspect the evidence for one operation. |
| `filetype catalog coverage --mime application/pdf` | Report coverage, unresolved claims and review needs. |
| `filetype capabilities discover` and `filetype capabilities status` | Refresh or display local observations. |
| `filetype capabilities verify --mime application/pdf` | Run maintainer checks on controlled fixtures. |
| `filetype inspect --json report.pdf` | Report file properties and examination limits. |
| `filetype apps --compare okular,xournalpp report.pdf` | Compare selected tools. |

Keep application identities and capability claims in `sources/data/application-catalog.json`.
The capability companion files are `sources/data/capability-actions.json` and `sources/data/capability-evidence.json`.
Place evidence validation and assessment in `sources/catalog/`, local adapters in `sources/discovery/` and PDF inspection in `sources/inspect/`.
The CLI and GTK chooser consume the shared result.

## Delivery order and expansion

Start with A and B.
Then C–D, E–G, H and I can progress independently.
The first milestone covers A–F: trace a PDF text extraction recommendation to a manual and a reproducible check.
Combine the results in J, expose them in K and measure them in L.

After the PDF review, prioritize raster images, archives, audio, video, CSV and structured data, then vector graphics and office documents.
Follow with geospatial data, source code, and scientific and engineering formats.
Choose the next family based on user goals, available evidence and reproducible checks.
