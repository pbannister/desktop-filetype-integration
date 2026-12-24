# The Application Catalog

The catalog answers a second question — *what could open this file?* — for
applications that are **not installed**. Installed applications are discovered
from the desktop, so the catalog does not duplicate them; it adds the
applications worth offering when the desktop has nothing.

The shipped data is `sources/data/application-catalog.json`.
It is version-controlled, validated by `filetype catalog validate`, and checked
by `make test`.

## Why curate instead of scrape

A package index knows package names, not *what an application is for*. A ranking
needs a purpose sentence and a judgement about maturity and usefulness that a
package description rarely gives. The catalog is small enough to review and
specific enough to be useful. It is not a package manager: every install hint
is a starting point, and a distribution may name or version the package
differently.

The sources are the projects' own documentation and homepages, distribution
package indexes, and Flathub application IDs. A Flathub page that names a
"Project Website" and a Debian tracker page's "upstream web homepage" link are
used to fill a missing `homepage`. `scripts/catalog-enrich-flathub.sh` and
`scripts/catalog-enrich-debian.sh` perform that enrichment explicitly; neither
is part of the portable build. Package names were checked on
Ubuntu 26.04 (2026-10-22; the widened presentation, calendar, contact, and
subtitle categories re-checked 2026-11-20); Flatpak IDs are the Flathub
application IDs. The
catalog carries no license or download URL requirement: it never downloads an
application, it prints the command the user's package manager already knows.

## Enriching homepages

Enrichment is an explicit user step; nothing in the build or the tests runs it.
`filetype catalog-enrich --status` reports the catalog's size, its file age, the
homepages present and missing, and how recently each missing entry was checked.
It reads only local files, so it makes no network request.
A run checks the entries that lack a homepage and were never checked, or were
last checked longer ago than `--older-than` allows (`day`, `week` by default,
`month`, or `any`).
It checks at most 50 entries unless `--limit N` or `--no-limit` says otherwise.
`--workers N` sets the number of concurrent requests (16 by default, at most
256), and `--workers full` runs one request per entry of each batch of 25.
Progress lines on standard error report the checked, found, and failed counts and
the elapsed seconds, and each batch reports when it is done.
The catalog file is rewritten only when a batch finds a homepage, because the
catalog is embedded in the binary and a rewrite triggers a rebuild.
Each check's time and result go to `~/.cache/gnome-filetype-integration/catalog-enrich-checks.json`,
or to the path given by `--state`, so an entry with no homepage is not fetched
again on the next run.
An entry whose site gave no answer (no network, a timeout, a rate limit, or a
server error) is reported as `unreachable` and not recorded, so the next run
tries it again.

## Matching

A clue match is the most specific match (`filename:makefile` for an editor
facing a Makefile), followed by an exact MIME type or extension, then a
wildcard family, related extension or type, ancestor, and category. A category
match is the broader fallback. For a package, AI, or wallet format, the broad
category adds nothing when a specific match exists: Flatpak is not offered for
an AppImage merely because both are packages, PyTorch is not offered for a GGUF
file merely because both are AI models, and a password manager is not offered
for a Wallet pass merely because both are data. Other categories stay as a
fallback, because a generic image or document tool may still open a type that
another application names exactly.

Purpose roles resolve the question the chooser asks: which application should
open this file. An application whose roles are only auxiliary — `run`,
`convert`, `inspect`, `extract`, `process`, or `compile` — has its match capped
below an editor or viewer of the same kind, so the Python interpreter is not
the first suggestion for a `.py` file and Poppler utilities are not above a PDF
viewer. The cap does not apply when running or inspecting is the purpose of the
kind (`ai` models and executables), and a `library` role keeps its specific band
so a companion library is still offered before generic tools.

Every catalog entry declares its roles explicitly. `filetype catalog validate`
checks the purpose sentence against the roles: a strong role word in the
purpose, such as editor, converter, extractor, inspector, runner, manager,
player, presenter, compiler, library, or their verbs, must appear in the
declared roles. An entry that claims only `view` while its purpose promises an
editor or converter fails validation and names the missing role.

The chooser's Relevant tab groups the ranked suggestions into **Open and edit
tools** and **Auxiliary tools** (convert, run, inspect, extract, process,
compile, and library), preserving the ranked order within each group. The
command line, `filetype apps`, `filetype identify --apps`, and the JSON
documents keep the single ranked list unchanged.

`filetype identify` and `filetype apps` accept `--intent view|edit|run|convert|inspect|extract|manage`.
With an intent, applications whose purpose roles fit it rank above those that
do not, for installed applications as well as catalog matches, so a desktop
default that only runs a script does not hide a viewer when the intent is to
view it. The intent is added as a reason on each ranked application, and the
text output shows each application's role, usefulness, and reasons.

When a file sits in a source tree — detected by a bounded parent-directory walk
for `.git`, `package.json`, `Cargo.toml`, `pyproject.toml`, `CMakeLists.txt`,
or a `src` directory — language-specific editors and build tools receive a
ranking bonus over generic text editors. The language comes from the file's
extension, not from a guess at the project's contents. Project context adds a
reason and a note; it never changes the chosen MIME type or the confidence.
The walk checks at most 16 ancestors and reads no file content.

A Flatpak-hosted desktop entry runs through `/usr/bin/flatpak`. That launcher
is not the application, so it must not identify the Flatpak tool as installed
for the hosted application's file.

## Schema

```json
{
  "id": "org.gimp.GIMP",
  "name": "GIMP",
  "purpose": "Raster image editor for retouching, composition, and conversion.",
  "kind": "gui",
  "maturity": "mature",
  "popularity": 95,
  "usefulness": "primary",
  "roles": ["edit", "view"],
  "handles": {
    "mime": ["image/png", "image/jpeg"],
    "extensions": ["xcf", "psd"],
    "categories": ["image", "drawing"],
    "clues": ["filename:makefile"]
  },
  "install": {
    "apt": "gimp",
    "flatpak": "org.gimp.GIMP"
  },
  "homepage": "https://www.gimp.org/",
  "about": [
    "https://en.wikipedia.org/wiki/GIMP",
    "https://github.com/GNOME/gimp"
  ],
  "desktop_ids": ["gimp.desktop"],
  "binary": "gimp",
  "notes": ""
}
```

- `id` — a stable identifier, ideally a reverse-DNS application ID.
- `name` — the name a person sees.
- `purpose` — one sentence, written for someone who does not know the project.
- `kind` — `gui` or `cli`.
- `maturity` — `mature`, `stable`, `beta`, `experimental`, or `legacy`.
- `popularity` — 0 to 100, an editorial estimate.
- `usefulness` — `primary`, `general`, `specialized`, `companion`, or
  `fallback`.
- `usefulness_by_category` — optional per-category overrides of `usefulness`.
- `scope` — optional `focused` or `general`; omitted, it defaults to `focused`
  when the entry handles one category and `general` otherwise.
- `roles` — optional purpose roles: `view`, `edit`, `play`, `present`,
  `manage`, `run`, `convert`, `inspect`, `extract`, `process`, `compile`, or
  `library`. When omitted, a GUI application defaults to `view` and a CLI
  application defaults to `run`.
- `handles` — at least one MIME type, extension, or category. MIME patterns may
  end in `/*` for a family. Extensions omit the leading dot. Optional `clues`
  lists `filename:`, `shebang:`, `container:`, or `signature:` tokens the
  application handles, such as `filename:makefile` or `shebang:python`.
- `install` — at least one of `apt`, `flatpak`, `snap`, or `url`. A `url` is a
  vendor download page, not a direct binary.
- `homepage` — optional; the project page shown first by the About link.
- `about` — optional extra reference pages (for example Wikipedia and the
  source repository), used after `homepage` and before package pages.
- The About candidates are built in this order: a catalog `homepage` (or, when
  it has none, the installed application's AppStream homepage), `about`,
  `install.url`, Flathub, Snapcraft, and direct package pages
  (`tracker.debian.org`, `sources.debian.org`, Launchpad, Repology). The
  catalog page is reviewed here; AppStream metadata comes from the installed
  package and can be stale. Package pages are guessed only for an uncataloged
  application: a program under a system bin directory, or a simple desktop id.
  An AppImage path and a reverse-DNS desktop id are not package names.
  Package search pages are not used: a search page answers HTTP 200 even when
  it finds nothing, which makes it a false positive. On click the chooser shows
  the candidates grouped by category, keeps every link disabled, probes them
  concurrently with short HEAD requests (one-byte GET fallback), and enables
  only the links that answer. Each site is visited at most once per local day;
  `filetype about-history` shows the recorded date, result, and status.
- `desktop_ids` — optional; used to notice that a catalog application is
  already installed but not registered for this type.
- `binary` — optional; used to notice a command-line application on `PATH`.
- `notes` — optional caution or context.

## What the estimates mean

### Maturity

| Value | Meaning |
| ----- | ------- |
| `mature` | Long-lived, widely used, stable interfaces; the default choice. |
| `stable` | Released and dependable, but younger or narrower than the mature group. |
| `beta` | Usable, still changing, may lose data or formats. |
| `experimental` | Interesting, not for a file someone needs to keep. |
| `legacy` | Still works, but maintained slowly or superseded. |

Maturity follows the upstream project's own release status and the packaging
reality on a current distribution. It is not a security audit.

### Popularity

A 0–100 editorial estimate of how widely the application is used, not a count
of installs. It exists to break ties between applications that handle the same
type equally well: a household name should appear before an obscure equivalent.
It is deliberately coarse; a difference of five points means little.

### Usefulness

Usefulness is relative to the file kind, not a global rank:

- `primary` — a natural first choice for most of the kinds it handles.
- `general` — a good all-purpose choice, often one of several.
- `specialized` — the right tool for a narrower job, not the default.
- `companion` — useful alongside another application, not alone.
- `fallback` — better than nothing when nothing else matches.

A specialized RAW developer is more useful for a `.cr2` than a general image
viewer, even though the viewer is more popular overall. The ranking uses the
match specificity first, then these weights.
`usefulness_by_category` overrides `usefulness` for one kind, so an entry that
is only `general` overall can still be `primary` for the kinds it is built for.
At the same specificity a `focused` entry ranks above a `general` one, so a
tool built for one kind is not buried under a suite that also handles it.

## How ranking uses the catalog

1. Installed applications are scored first: default, then exact type, then
   inherited type; an unavailable program is demoted.
2. A catalog application that is installed but not registered for this type is
   moved into the installed list, with that fact stated.
3. Remaining catalog matches are ordered first by match specificity (exact
   clue, exact MIME, wildcard family, direct extension, related extension
   family, ancestor type, category), and only within the same specificity band
   by usefulness, maturity, popularity, installation state, and whether the
   application is graphical. A direct extension always precedes a generic
   ancestor such as `text/plain`. Auxiliary tools for the kind have their match
   capped at the auxiliary band below open-capable editors and viewers.
4. Results are split into installed and available, so the window can say "you
   can open it now" before "you could install this".

The weights are in `sources/catalog/application_catalog.cpp`;
`MATURITY_WEIGHT`, `USEFULNESS_WEIGHT`, and `KIND_WEIGHT` are the knobs.

## Coverage

At build time, `scripts/program-build.sh` writes
`dataflow.out/catalog-stats.json` with the MIME type count, the extension count,
the catalog size, and the number of known types without an installed handler.
The build fails if any known type has no installed or suggested application.

The catalog's categories are the same categories the identifier assigns:
directory, text, code, document, spreadsheet, presentation, drawing, image,
audio, video, font, archive, package, executable, database, data, model, AI
model, CAD, disk image, ebook, email, calendar, contact, wallet pass,
subtitle, binary, web.

The shared MIME database does not know the newer model formats, so the index
adds them as built-in types: `application/x-gguf` (`.gguf`),
`application/x-ggml` (`.ggml`), `application/x-safetensors`
(`.safetensors`), `application/x-onnx` (`.onnx`), `application/x-tflite`
(`.tflite`), `application/x-mlmodel` (`.mlmodel`), `application/x-keras`
(`.keras`), `application/x-pytorch` (`.pth`), and
`application/x-torch-checkpoint` (`.ckpt`). Their extensions are specific
enough to name the type. `.pt`, `.bin`, `.pkl`, `.joblib`, `.npy`, and `.h5`
stay with their existing generic or unrelated types, because the name alone
cannot tell a model from another use of the extension.

## Adding an application

1. Add one object to `applications` in the JSON.
2. Give it a purpose, a maturity, a popularity, a usefulness, at least one
   handle, and at least one install hint.
3. Run `filetype catalog validate` and `make test`.
4. If it handles a new category or MIME family, add the category to the
   coverage test's expectations only when it is a new project category.

Duplicate identifiers and duplicate `(id)` entries are refused. A malformed
entry names itself in the error, so a bad edit does not take the tool down.
