# Decision: Remaining file clues — 2026-12-20

Input to: the `TODO.md` item "document and evaluate the remaining file clues",
and to any future task that implements an accepted clue.
This record evaluates and decides; it does not implement a new clue by itself.

## Question

Which clues beyond the MIME type, the extension, and the four cheap clues
already implemented should identification and ranking use, and with what
precedence, confidence, cost, privacy rule, and presentation?

## Evidence

### Cheap clues already implemented

These four clues live in `sources/clues/file_clues.cpp`.
`collect_clues` returns them strongest first: signature, container, shebang,
filename.
The identifier uses a clue to supply the type only when the primary witnesses
are generic, or when an AppImage signature overrides its base ELF type.
A clue never overrides a specific, disagreeing content type from libmagic.

| Clue | Evidence recorded | Confidence | Cost | Precedence and limit |
| --- | --- | --- | --- | --- |
| AppImage ELF signature | `signature:appimage`; bytes `AI\x01` or `AI\x02` at offset 8 of an ELF header | 0.96 | At most 512 header bytes; one file open | Highest of the clues; overrides an ELF/libmagic base type when the signature is present |
| ZIP container members | `container:epub`, `container:odf-*`, `container:jar`, `container:apk`, `container:word`, `container:spreadsheet`, `container:presentation`; member names and a bounded `mimetype` entry | 0.90–0.95 | Only when magic is a generic container; one ZIP directory read, at most 2,000 members and a 256-byte `mimetype` entry | Below the signature; supplies the type only when magic and name are generic |
| Shebang | `shebang:<family>`; interpreter on the first line | 0.88 | At most 512 header bytes; no subprocess | Below the container; supplies the type when bytes and name are generic and the MIME type is known |
| Well-known filename | `filename:makefile`, `filename:dockerfile`, `filename:cmake`, `filename:build`, `filename:documentation`, `filename:shell-config`, `filename:git`, `filename:environment` | 0.75–0.90 | One basename check; no file read | Lowest of the four; mostly guides ranking and explains purpose; not used to override a specific content type |

The ZIP container reader and the AppImage reader are the only ones that read
bytes beyond the header; the filename clue reads no file content.
A forged filename or a ZIP archive with a `word/` directory can still produce
a false positive, which is why a clue is reported as evidence rather than
hidden.
The current bounds are a performance contract: a huge, truncated, encrypted,
or hostile ZIP must never be extracted, executed, or read without a cap.

### Embedded-metadata clues

Candidate evidence:

- EXIF and XMP camera make and model in JPEG, TIFF, PNG, and RAW files.
- PDF producer, creator, and page count.
- OOXML document properties in `docProps/core.xml` and `docProps/app.xml`.
- Audio and video tags (title, artist, codec, duration) in ID3, Vorbis, MP4,
  and Matroska files.
- Font family and style names in TrueType and OpenType tables.

All of these are file content and therefore untrusted text.
A camera make, PDF producer, tag, or font name can be forged, arbitrarily long,
or contain control characters and markup.
Metadata must never be uploaded, fetched, executed, or shown as instructions.
Reading these records needs either a new dependency or a careful bounded parser
for TIFF/EXIF, PDF objects, XMP, OOXML ZIP parts, ID3/MP4/Matroska boxes, and
SFNT tables; the cost is much higher than the four existing clues.
For most metadata the value is descriptive rather than type-decisive: a camera
name does not tell whether a JPEG is a photo or a scan, and a PDF producer does
not change the MIME type.
The page count and duration are bounded numeric facts; the rest are display
strings.

### Context clues

Candidate evidence:

- Sidecar files: `.mtl` beside `.obj`, subtitle files beside a video, and
  textures beside `.blend`.
- Project markers: `.git`, `package.json`, `Cargo.toml`, `pyproject.toml`, and
  `CMakeLists.txt` in an ancestor directory.
- Directory conventions: `Downloads`, `Screenshots`, and `src`.

A sidecar lookup requires listing or stating sibling paths and can surprise a
user whose directory is large or on a slow network mount.
A project marker requires bounded parent-directory checks only; it reads no
file content and can be capped by a fixed number of parent levels.
A directory name is a weak convention: a `Downloads` directory can hold any
kind of file, and a `Screenshots` directory does not guarantee a PNG.
Project markers are useful for ranking, where a source-tree context is a
statement about the project rather than a claim about the file's MIME type.
The purpose-role task already needs project markers for ranking, so that clue
is accepted for ranking only.

### Text-content heuristics

Candidate evidence:

- JSON, XML, YAML, and CSV shape from the first few KiB of text.
- Markdown headings and code fences.
- Encoding, line length, and byte entropy.

These are tie-breakers at best. A file can be valid JSON and valid YAML; a
Markdown document can contain XML snippets; a small binary file can look like
text; a long single-line text file can look unusual without being a different
format.
A heuristic must never override a specific MIME type or a specific name.
Reading a bounded prefix (for example the existing 512-byte header or at most
4 KiB) keeps the cost low, but the false-positive risk is high enough that the
heuristic should run only when the bytes and name are both generic text, and
should only suggest a type when it has an explicit, tested shape rule.
No content sample may leave the machine; the text itself is untrusted data.

### Local-only user signals

Candidate evidence:

- `mimeapps.list` default and added associations.
- `recently-used.xbel` application choices for sibling files.

These files describe the user's habits and can expose private filenames and
application use.
They are local-only inputs: there must be no telemetry and no network request,
and the user needs an explicit opt-out (for example an environment variable or
a documented local setting) before any such signal is read.
A `mimeapps.list` entry is already read to resolve the current default; using
its history as a ranking clue is a separate decision because a working default
comes from the same file and may be stale.
`recently-used.xbel` is a larger personal record with bookmarks and timestamps;
it should not be read by default.
If a sibling choice is ever used, it may only suggest an application within the
same file kind and within the existing ranked list; it must never determine the
MIME type, raise confidence, change the default, or override a specific witness.
Even then, an opt-out must be explicit, documented, and tested with a sandboxed
`HOME`.

## Options ladder

- Rung 0 — Keep the four implemented clues and add no new clue.
  Cost: none beyond the existing bounds. Buys: a fast, deterministic, private
  identifier with evidence a person can check.
- Rung 1 — Add project markers as a ranking-only context clue.
  Cost: a bounded parent-directory stat walk (at most 16 ancestors), no file
  content read. Buys: language-specific tools and build tools can outrank
  generic text editors in a source tree. This is the only rung accepted now.
- Rung 2 — Add one bounded text-content tie-breaker for generic text.
  Cost: a small prefix read and shape rules, plus tests for each shape and for
  never overriding a specific type. Buys: fewer unknown plain-text files.
  Deferred until a concrete file kind shows the need; the name and magic
  already cover the common cases.
- Rung 3 — Add bounded embedded-metadata parsing for one container family at a
  time (for example PDF page count, then EXIF, then audio tags).
  Cost: a parser or a dependency, untrusted-string handling, and privacy
  review for every field. Buys: descriptive facts and a few numeric
  tie-breakers. Deferred; no current chooser decision needs metadata to
  choose an application.
- Rung 4 — Add sidecar and directory-convention lookups.
  Cost: directory listings on potentially slow or large mounts, ambiguity
  about which sibling is authoritative, and false positives from directory
  names. Deferred; a sidecar suggests a companion file, not the file's own
  kind.
- Rung 5 — Read local-only user-history signals from `mimeapps.list` and
  `recently-used.xbel`.
  Cost: the highest privacy cost, an explicit opt-out, retention semantics, and
  a separate test sandbox for personal data. Deferred until a user asks for
  it; the default remains no reading of `recently-used.xbel`.

Lower rungs are exhausted before paying for a higher rung.
Rung 1 is accepted now; Rungs 2–5 stay decisions for later work rather than
implicit implementation.

## Decision

- Accept only the project-marker context clue (Rung 1), for ranking and
  explanation only.
  - Precedence: after type selection; it never changes the chosen MIME type
    or the confidence.
  - Confidence: not a confidence input; it adds a ranking reason, not a
    number.
  - Performance budget: at most 16 ancestor directories and a stat of a fixed
    marker list per directory; no file content is read.
  - Privacy note: local metadata only; no upload, no telemetry, no network;
    only the marker filename and language are shown, not the absolute root
    path.
  - JSON/chooser presentation: a recommendation note and the matching
    application's reason line; it is not a `clues` item with a MIME type.
- Defer embedded metadata (Rung 3).
  - Precedence: descriptive evidence only; never overrides a specific MIME
    type or a conflict; may be a tie-breaker only when the primary witnesses
    are generic.
  - Confidence: any metadata-supplied type suggestion is capped at 0.80 and
    must carry `unverified`/untrusted labeling until corroborated.
  - Performance budget: bounded prefix or declared container part only; a
    per-file cap on bytes and records, with a hard skip for oversized files.
  - Privacy note: metadata is untrusted text; never upload, execute, fetch a
    referenced URL, or display as markup; escape and truncate every value.
  - JSON/chooser presentation: a separate `metadata` object with source,
    field, and truncated value, and a Why row labeled "Metadata (untrusted)".
- Defer text-content heuristics (Rung 2).
  - Precedence: tie-breaker only after bytes and name are generic text; never
    overrides a specific MIME type.
  - Confidence: at most 0.65 when it supplies a type; no confidence increase
    when it only corroborates.
  - Performance budget: at most 4 KiB read for generic text; no full-file scan,
    no entropy over the whole file.
  - Privacy note: local-only, never upload, treat bytes as untrusted data.
  - JSON/chooser presentation: a `clue` with kind `text` only when the rule
    fires, with a short description, never the sample itself.
- Defer sidecar, directory, and local-user clues (Rungs 4–5).
  - Precedence: none for type selection; if later accepted, sidecar/user
    signals are ranking-only and a directory convention is a weak tie-breaker.
  - Confidence: no confidence change; any suggested type from a sidecar is
    capped at 0.60 and requires an explicit label.
  - Performance budget: one directory listing and bounded recent-file record
    count; skip on network mounts, permission errors, or huge directories.
  - Privacy note: no telemetry, no upload, explicit opt-out for user-history
    signals, and `recently-used.xbel` is not read by default; sidecar content
    is untrusted text.
  - JSON/chooser presentation: context hints in `notes`/Why as suggestions, not
    as definitive clues; user-history suggestions must name the opt-out and
    never alter the default association.

## Consequences

- The four cheap clues keep their existing precedence and bounds.
- Project context can promote language tools in a source tree without changing
  identification or confidence; existing non-source-tree ordering is
  unchanged.
- No new dependency or privacy surface is introduced by this decision.
- A future implementation of Rungs 2–5 must add its tests, performance bound,
  privacy note, and JSON/chooser shape first, as a separate task.

## What reopens this decision

- A real downloaded file is misidentified or unhelpful because the MIME type
  and the four cheap clues are insufficient.
- A user asks for metadata display or a source-tree-aware ranking beyond
  project markers.
- A privacy review or a user request asks for local-only `mimeapps.list` or
  `recently-used.xbel` integration.
- A parser dependency becomes available with a demonstrated bounded cost.
