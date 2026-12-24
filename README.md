# Desktop filetype Integration (C++)

Intelligent handling of every known file type on Linux.

This repository is the C++ implementation of the same project: every program,
reader, identifier, catalog, launcher, desktop integration, and graphical
chooser is written in C++17.  Nothing in the implementation or the installed
product requires Python.

A downloaded file whose type has no installed application is dead weight: the
desktop shows an icon, double-click does nothing useful, and the only advice is
"install something". This project identifies the file from its bytes and its
name, explains the evidence, and offers a ranked list of applications that can
consume it — installed applications first, then the ones worth installing,
with the package command for each.

The same work is available in four places:

- **Double-click** a file with no working handler opens the **Discover Applications…** window.
- **Right-click** any file in Nautilus offers *Choose Application…* and
  *Inspect File Type* when the optional Nautilus C extension is built and
  installed.
- **Right-click** any file in Omarchy's Folio offers *Choose Application…*,
  and the details column shows the file type, confidence, and recommendation
  when the installed Folio plugin is active.
- **Open With** lists the chooser for every known type, even when a working
  handler already exists.
- **`filetype`** on the command line carries every capability, with stable JSON.

The chooser has four standard tabs: **Installed**, **Relevant**, **Why**, and **About**.
For files with catalog actions, **What can I do?** lets you expand several tasks and compare tools.
Each tool explains how it handles the task and whether it imports the document.
**Open** starts the application and leaves the operation to you.
**Installed** lists applications already on the machine and marks the
desktop default. **Relevant** groups applications worth installing into open
and edit tools and auxiliary tools, shows twelve suggestions at first, and
offers **Show all** for the rest. **Why** shows the identification evidence and
the command-line equivalents. **About** starts with the project version and
links to the GitHub repository and the project page. Each application row has an
action button on the left and an **About** action beside the name. Rows also
carry purpose-role, default, and terminal badges plus the first reasons the
application is suggested.

The **About** action opens a list of candidate pages for that application. It
includes the AppStream project page, catalog project and reference pages, the
vendor page, Flathub, Snapcraft, and distribution package pages. Pages are
grouped by category and ordered by relevance. Each link starts disabled while
the chooser probes it with a short HEAD request, falling back to a one-byte GET
when HEAD is rejected. The chooser enables the link when the site answers. Each
site is visited at most once per day, and `filetype about-history` lists the
date, result, and URL of each visit.

Each chooser process has its own application identity, so a second launch cannot
activate a window in another session. **Close**, **Escape**, and **Ctrl+Q** all
close the window. The install dialog's **Run** button starts the selected
install, streams its output and exit status into the dialog, and shows a short
**What changed** summary. The summary reports whether the new application
registers the file type and whether the default changed. The GTK4 window has
explicit accessible names for the action, About, and Show all controls, and it
has a checked keyboard focus order. An Xvfb test guards the window build against
regressions. The chooser itself is never listed as an installed application.

**Status: implemented and tested** (2026-12-20). The identifier, the MIME
index, the desktop discovery, the catalog, the GTK4 chooser, the handler
install and uninstall, and the command line are built in C++17. The test suite
runs with `make test`; the GTK window is exercised under Xvfb. Release and page
publishing use the repository's `make release` and `make site` targets. See
`TODO.md`.

## The problem, in one example

A `.step` CAD file arrives on a machine without FreeCAD. `file` says
`text/plain`; the name says `model/step`, a type the MIME database knows but the
desktop has no handler for. A stock GNOME desktop offers nothing. With this
project installed, double-click opens a window that says:

- the file is a *STEP model* (`model/step`);
- the name was the decisive evidence, because the bytes are only text;
- no installed application can open it;
- these applications could, why each is suggested, and the exact install
  command for each;
- the equivalent `filetype identify`, `filetype apps`, and `filetype open`
  commands, with a copy button.

The file is never uploaded, executed, or modified.

## Installing

From a checkout:

```sh
make build          # stage the program and its build-time version
make test           # the sandboxed test suite
make install        # install into $HOME/.local, then register the handler
```

`PREFIX` installs elsewhere. `FILETYPE_INTEGRATION_NO_HANDLER=1` installs the
tools and registers nothing; `filetype handler install` remains available at
any time and can be reversed with `filetype handler uninstall`.

A release tarball can be installed the same way:

```sh
curl -fsSL https://raw.githubusercontent.com/pbannister/gnome-filetype-integration-cpp/master/scripts/install.sh | sh
```

The installer checks the download against the release's `SHA256SUMS`, installs
under `$HOME/.local` (or `PREFIX`), and then runs the handler registration.
The registration writes only under `$XDG_DATA_HOME`, `$XDG_CONFIG_HOME`, and
the temporary directory; it never needs root. The installation also places a
Folio plugin under `$PREFIX/share/folio/plugins/filetype`, which Omarchy's
Folio reads from `$XDG_DATA_HOME/folio/plugins/filetype` when `PREFIX` is
`$HOME/.local`. The plugin requires `filetype` and `jq` on `PATH`.
`FILETYPE_INTEGRATION_NO_HANDLER=1` installs the tools without registering the
handler, and `filetype handler uninstall` reverses a registration.

`scripts/release-package.sh` makes the assets a release publishes, and
`make release-publish` (with the GitHub CLI authenticated) tags the commit and
publishes them.

## Commands

| Command | Purpose |
| ------- | ------- |
| `filetype identify FILE…` | identify files and list the applications that can open them |
| `filetype identify --apps FILE` | also list the applications worth installing |
| `filetype identify --json FILE` | the same facts as one JSON document |
| `filetype apps FILE` | list installed and suggested applications for a file |
| `filetype apps --mime TYPE` | ask about a MIME type instead of a file |
| `filetype apps --actions FILE` | list tasks and compare the tools that support each one |
| `filetype apps --action annotate FILE` | compare PDF annotation tools and their import requirements |
| `filetype identify --intent view\|edit\|run\|convert\|inspect\|extract\|manage FILE` | rank applications by the action you want to take with the file |
| `filetype open FILE` | open with the default, or the best installed application |
| `filetype open --app NAME FILE` | open with a named application |
| `filetype open --print …` | print the exact command without starting anything |
| `filetype scan [DIR…]` | find files no installed application can open (default: `~/Downloads`) |
| `filetype scan --unhandled-only --fail-on-unhandled DIR` | exit 4 when help is needed, for scripts |
| `filetype choose FILE` | open the graphical chooser |
| `filetype handle FILE` | the desktop entry point; what double-click runs |
| `filetype handler status` | report the entry, the manifest, the type count, and the defaults owned |
| `filetype handler install` | register the chooser and set defaults for unhandled types |
| `filetype handler uninstall` | restore the previous defaults and remove the files |
| `filetype types --ext EXT` | describe an extension in the MIME database |
| `filetype types --mime TYPE` | describe a MIME type, its aliases, parents, and extensions |
| `filetype catalog stats` | catalog size, categories, MIME patterns, and extensions |
| `filetype catalog search QUERY` | search the curated application catalog |
| `filetype catalog show ID` | every fact recorded about one application |
| `filetype catalog validate` | check the shipped catalog against its schema |
| `filetype catalog-enrich --status` | report the catalog's size, age, and homepage check counts (no network) |
| `filetype catalog-enrich [--dry-run] [--limit N \| --no-limit] [--older-than day\|week\|month\|any] [--workers N\|full]` | fetch missing homepages explicitly (network) |
| `filetype about-history` | list the About sites visited, their date, result, and URL |
| `filetype about-history --clear` | forget the recorded About visits |
| `filetype doctor` | check this machine's `file`, MIME database, desktop, GTK, catalog, and handler |
| `filetype version` | print the build-time version |
| `filetype --help` | print the command list |

`--json` is available globally or on any subcommand. The document always starts
with `"schema": 1` and never changes shape within a schema version.

Exit codes:

| Code | Meaning |
| ---- | ------- |
| 0 | success |
| 1 | a requested file or operation failed (a missing file is a finding) |
| 2 | usage error, including an unknown option; put `--` before a name that starts with a dash |
| 3 | the handler or application is not installed |
| 4 | `scan --fail-on-unhandled` found at least one file that needs help |

## How a file is identified

Two independent witnesses are used, and both are shown in the report:

1. **The bytes** — `file --mime-type --mime-encoding`, which reads the libmagic
   database at `/usr/share/misc/magic.mgc` (or the distribution's equivalent).
   If the `file` utility is absent, the identifier says so and continues.
2. **The name** — the shared-mime-info globs, parsed from `globs2`, `aliases`,
   `subclasses`, the package XML files for descriptions and icons, and the
   `mime.types` files for extensions the desktop database does not carry.

The decision follows the evidence:

- If both agree, the more specific type wins. A `.docx` whose bytes are a ZIP
  container is still a Word document; a `.tar.gz` is a compressed tar, not a
  bare gzip stream.
- If the bytes are a generic container (`text/plain`, `application/zip`,
  `application/octet-stream`, `application/x-empty`), the name supplies the
  type. This is how an empty `.png` or a Markdown file is identified.
- A template language whose body is HTML is named by its language, not its
  body: a `.php` file that starts with `<html>` is a PHP script, not an HTML
  document. The same applies to JSP, ASP.NET/Razor, ERB, EJS, Handlebars,
  Mustache, Twig, Liquid, Nunjucks, Jinja, Pug, Haml, Slim, ColdFusion, Vue,
  Svelte, Astro, JSX/TSX, and server-side includes.
- An AppImage is an ELF executable with the application filesystem appended, so
  the bytes describe an executable and the name describes the bundle. The
  `.AppImage` name wins, and the file is reported as an AppImage rather than as
  a conflict.
- If the bytes are specific and disagree with the name, the **bytes win** and
  the report names both types. A PNG renamed to `.txt` is reported as a PNG
  with a conflict, not silently as text.
- If nothing is known, the type is `application/octet-stream` with low
  confidence, and the chooser still offers binary-aware tools.

Beyond the MIME type and the extension, the identifier records cheap,
deterministic clues:

- a `#!` line and the interpreter it names, such as Python or a shell;
- well-known filenames such as `Makefile`, `Dockerfile`, `CMakeLists.txt`,
  `README`, `.bashrc`, `.gitconfig`, and `.env`;
- the member names of a ZIP container, which distinguish Word, Excel,
  PowerPoint, OpenDocument, EPUB, Java archive, and Android package files even
  without an extension; the container reader reads a bounded directory and
  `mimetype` entry, never extracts or executes a member, and skips oversized
  or many-member archives;
- the AppImage signature bytes in an ELF header.

Each clue appears in the JSON report and in the **Why** tab. A clue can supply
the type when the bytes and the name are generic, and it guides application
ranking toward tools that are useful for that purpose.

Confidence is a label (`high`, `medium`, `low`) plus a number for scripts. It is
not a probability; it describes which witness was decisive and whether the two
agreed.

## Discovering PDF tools

Run `filetype apps --actions --mime application/pdf` to explore the catalog without selecting a file.
Each heading includes an action name you can use with `--action`.
For example, `extract-images` retrieves embedded images, while `render-pages` produces an image of each whole page.
Use `recognize-text` for scanned pages and `extract-text` for selectable text.

Add `--installed-only` to restrict the results to locally detected tools.
Add `--json` for an `actions` array with a `tools` list for each task.
These commands describe operations; they never run them or change your default application.

The pilot covers PDF documents.
The catalog records each capability against an exact MIME type and distinguishes direct support (`native`) from importing content (`import`).
`sources/data/capability-actions.json` defines each action identifier, display label, intent, input conditions, and expected output.
The `curated` evidence label means the description is an editorial assessment.
`sources/data/capability-evidence.json` links documentation sources, package metadata, and verification results to the same claim key.
`filetype catalog validate` checks those records against the catalog.
The chooser does not test your installed version or inspect the document for features such as selectable text.
An empty list means the catalog has no matching record.

## How applications are ranked

1. **Installed applications** discovered from desktop entries
   (`MimeType=`), including the desktop's default from `mimeapps.list` or GIO.
   The default ranks first; an exact type match beats an inherited one.
2. **Curated catalog applications** that are already installed but not
   registered for this type appear in the installed list, marked as such.
3. **Catalog suggestions that are not installed** follow, ordered by match
   specificity first — exact clue, exact MIME, wildcard family, direct
   extension, related extension family, ancestor type, category — then by
   usefulness, maturity, popularity, and whether the program is graphical.
   A `.kml` file therefore ranks Google Earth Pro, QGIS, and Marble above a
   text editor that only registers `text/plain`; a `.pkpass` file ranks
   GNOME PKPASS Integration, Passes, KDE Itinerary, and pkpass (Python) above
   the generic ZIP tools.
4. **Purpose roles** keep the suggestions honest for the question the chooser
   asks — which application should open this file. A viewer, editor, player,
   presenter, or manager ranks above a runner, converter, inspector, extractor,
   or processor of the same kind, so an editor comes before the Python
   interpreter for a `.py` file and Firefox comes before Poppler utilities for
   a PDF. For AI models and executables, running or inspecting is the primary
   purpose, so those tools keep their specific band; a Python companion
   library also keeps its specific band. A catalog entry can also declare the
   filename or shebang clues it handles, so Makefile editors explain why they
   match. Every entry declares its roles explicitly, and
   `filetype catalog validate` rejects a role that contradicts the purpose
   sentence. The chooser's Relevant tab groups open/edit tools separately from
   auxiliary tools, while the command line keeps the single ranked list.
   A file inside a source tree (found from project markers such as `.git`,
   `pyproject.toml`, `Cargo.toml`, `package.json`, or `CMakeLists.txt`) moves
   language-specific editors and build tools ahead of generic text editors
   without changing the MIME type or confidence.

The catalog records, for each application:

- a purpose sentence;
- a maturity estimate (`mature`, `stable`, `beta`, `experimental`, `legacy`);
- a popularity estimate from 0 to 100;
- usefulness for the kinds it handles (`primary`, `general`, `specialized`,
  `companion`, `fallback`);
- purpose roles (`view`, `edit`, `play`, `present`, `manage`, `run`,
  `convert`, `inspect`, `extract`, `process`, `compile`, `library`);
- the MIME types, extensions, categories, and filename or shebang clues it
  handles;
- install hints (`apt`, `flatpak`, `snap`, or a vendor URL).

The estimates are editorial, not telemetry: this project collects nothing.
The scale and the sources are stated in `documents/11-application-catalog.md`.

## Coverage

The MIME index on a typical machine has about 1,900 types and 2,200
extensions. The shipped catalog has 210 applications across 28 categories.
`dataflow.out/catalog-stats.json` records the coverage measured at build time,
including how many known types have no installed handler yet. Every known type
is required to have at least one installed or suggested application; the build
fails if that stops being true.

The catalog is deliberately curated, not exhaustive. It covers the common
document, image, audio, video, archive, ebook, font, data, CAD, 3D-printing,
disk-image, email, calendar, contact, subtitle, binary, security, and AI-model
formats. Adding an application is a JSON edit and `make test`.

The shared MIME database does not know the newer AI model formats, so the index
adds them as built-in types: GGUF, GGML, safetensors, ONNX, TensorFlow Lite,
Core ML, Keras, and PyTorch `.pth`/`.ckpt`. A `.gguf` file is identified as a
GGUF model and ranked for the local-LLM tools, including llama.cpp, LM Studio,
Ollama, KoboldCpp, Netron, and the Python GGUF bindings.

## What the installation writes

| Path under `$XDG_DATA_HOME` | What it is |
| --------------------------- | ---------- |
| `applications/filetype-handler.desktop` | the chooser entry, with every known file type and `Exec=filetype handle %f` |
| `icons/hicolor/scalable/apps/filetype-chooser.svg` | the chooser icon |
| `nautilus/extensions/filetype-nautilus.so` | the right-click extension, only when the extension was built |
| `folio/plugins/filetype/` | the Omarchy Folio plugin when installed under `$HOME/.local` |
| `gnome-filetype-integration/handler-manifest.json` | the record of what was written, what was backed up, and what each type opened with before |

The default association is changed only when:

- no installed application handles the type; or
- the current default names an entry that is not installed, or whose program
  is missing.

A working user default is never replaced. The chooser is still registered for
every type, so *Open With* lists it even when the default is untouched.

`filetype handler uninstall` restores a default only when it is still the
chooser; a choice the user made after installing is kept and reported. The
manifest is what makes that safe: without it, uninstall refuses rather than
guessing. `filetype handler install` writes a lost or damaged manifest again;
uninstall then clears the defaults that name the chooser.

The Nautilus extension is optional. It is a C ABI shared library built when the
libnautilus-extension development files are present. Without it, *Open With*
and the command line still work; `filetype doctor` and `filetype handler status`
say that the right-click extension is unavailable.

The Folio plugin is installed with the program as `share/folio/plugins/filetype`
under `PREFIX`. With the default `PREFIX` (`$HOME/.local`) that is Omarchy's
`$XDG_DATA_HOME/folio/plugins/filetype`. It requires `filetype` and `jq` on
`PATH`; without it, *Open With* and the command line still work.

## Security and privacy

- No telemetry and no uploads. The tool reads local files and local databases.
  The only network request is the About check the user explicitly starts: one
  short HEAD (or one-byte GET) per candidate site, at most once per site per
  day, with no file content sent.
- The file is never executed. Opening it is a separate, explicit action.
- Launching uses an argument vector, never a shell; a file name with shell
  metacharacters is one argument.
- The handler never runs as root. Registration is confined to the user's XDG
  directories.
- Untrusted files are data, not instructions: the chooser shows type facts and
  application choices, and never interprets file contents.

## Writing guidance

Human-facing prose, UI strings, warnings, errors, and command output follow the pinned shared writing guidance. `guidance.lock` pins `guidance-writing-v2026-12-23.3`, and `scripts/guidance-import.sh` unpacks it into `guidance.in/` (gitignored except `.gitkeep`). Read `guidance.in/checklist/writing-checklist.md` and `guidance.in/guidance/`. `make test` imports the bundle and runs `guidance.in/scripts/guidance-check.sh`; `tests/09-guidance-pin.sh` checks the pin.

## Development

```sh
make build     # configure with CMake, compile C++17, stage dataflow.out/build/program
make test      # all tests, including sandboxed handler install and Xvfb chooser
make guidance  # import the pinned writing-guidance bundle into guidance.in/
make site      # the static page set
make check     # the publish leak gate over site.out/
make status    # next TODO, last test result, working tree
sh scripts/catalog-enrich-flathub.sh --status    # report catalog size and check age (no network)
sh scripts/catalog-enrich-flathub.sh --dry-run   # check Flathub links (network)
sh scripts/catalog-enrich-debian.sh --dry-run    # check Debian tracker links (network)
```

The build needs CMake 3.16 or newer, a C++17 compiler, and zlib. GTK4 is needed
for the graphical chooser; without its development files the `filetype`
command, including `identify`, `apps`, `open`, `scan`, `handler`, and
`catalog`, still builds and works, and `choose`/`handle` report that the
chooser is unavailable. The optional Nautilus extension additionally needs the
libnautilus-extension development files. Warnings are treated as errors
(`-Wall -Wextra -Wpedantic -Werror`).

Tests are sandboxed: `HOME`, `XDG_DATA_HOME`, `XDG_CONFIG_HOME`, and
`XDG_DATA_DIRS` point at a temporary tree holding the fixture MIME database and
fixture desktop entries. No test reads or writes the real desktop. C++ unit
tests under `tests/unit/` are built by CMake and run by the shell tests in
`tests/`; the shell tests use `jq` for JSON assertions. The GTK test is
tool-gated on `xvfb-run` and GTK4.

## Top-level map

- `README.md` is the project overview.
- `AGENTS.md` is the coding-agent entry point; it points at `prompts/`, `common.in/`, and defines no rule.
- `TODO.md` tracks pending and completed project tasks.
- `rules.lock` pins the shared-rules bundle imported into `common.in/`.
- `guidance.lock` pins the shared writing-guidance bundle imported into `guidance.in/`.
- `prompts/` contains project-specific feature requirements, glossary terms, and tasks; shared rules and inherited documents are imported into `common.in/`.
- `documents/` contains human-consumption documents: identification, ranking, and the catalog methodology.
- `records/` contains version-controlled outcome, incident, and handoff records.
- `tools/` contains tool-specific rules.
- `sources/` contains the C++17 implementation:
  - `sources/util/` — JSON, text, path, process, and bounded ZIP helpers;
  - `sources/mime/` — the shared-mime-info index;
  - `sources/clues/` — shebang, filename, ZIP-container, and AppImage clues;
  - `sources/identify/` — the two-witness file identifier;
  - `sources/desktop/` — desktop-entry discovery and MIME default resolution;
  - `sources/catalog/` — the embedded curated catalog and ranking;
  - `sources/context/` — source-tree project context detection;
  - `sources/about/` — About candidates and the once-per-day probe history;
  - `sources/launch/` — argument-vector launching and fallback actions;
  - `sources/integration/` — reversible handler installation;
  - `sources/enrich/` — Flathub and Debian homepage enrichment;
  - `sources/tools/` — the `filetype` command line and GTK4 chooser;
  - `sources/nautilus/` — the optional Nautilus right-click extension;
  - `sources/data/` — the curated catalog JSON, chooser icon, and Folio plugin.
- `scripts/` contains the build, install, release, site, and status scripts.
- `tests/` contains the sandboxed shell tests and C++ unit tests.
- `dataflow.in/` contains the fixture MIME database, fixture desktop entries, and sample files.
- `dataflow.out/` contains the staged program, the generated version, and the catalog coverage report.
- `site.in/` and `site.out/` are the static page input and output.

## Project settings

- Automatic task commits: enabled (see `prompts/02-workflow.md` §7.1).
- Off-limits content: none declared. The tool reads only the paths named above
  and never indexes the user's home directory except for an explicit `scan`.
- Installation: the owner runs `make install` manually. The agent builds and
  tests the source, then reports that an install is needed; it does not request
  privileged escalation to update the user's `~/.local`.

## License

MIT. See [LICENSE](LICENSE).
