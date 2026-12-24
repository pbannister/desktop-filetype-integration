# TODO

## Open

### Evidence-based capability discovery

Start with the [discovery design](documents/17-capability-discovery.md) 
and the [PDF verification plan](documents/18-capability-verification.md).
The first milestone is a reproducible explanation of how Poppler extracts text from a PDF.

#### First milestone: evidence for PDF tools

* [x] A. Define and validate capability evidence records while preserving existing curated claims.
* [x] B. Centralize action names, intents, input conditions and outputs, preserving the 15 PDF action identifiers.
* [x] C. Review all 25 PDF claims against authoritative documentation and record sources, limitations and unresolved questions.
* [x] D. Report evidence and coverage in text and JSON, including missing, conflicting and outdated records.
* [x] E. Create deterministic PDF fixtures, independent expectations and a repeatable verification procedure.
* [x] F. Verify Poppler text extraction, image extraction, property inspection and page rendering separately.

#### Second milestone: recommendations for the selected file

* [x] G. Verify Ghostscript, QPDF and OCRmyPDF operations and write four repeatable graphical verification procedures.
* [x] H. Discover installed capabilities and dependencies locally and invalidate observations when components change.
* [x] I. Inspect PDF properties within resource limits and distinguish incomplete observations from confirmed absences.
* [x] J. Capture baseline scenarios before changing rankings, then explain recommendations using evidence, availability and file properties.
* [x] K. Improve the [GTK chooser](documents/17-capability-discovery.md#k-present-a-decision-the-user-can-check) and run the [chooser checks](documents/18-capability-verification.md#k-check-the-gtk-chooser).
    * [x] K1. Help users find a task and recover from an empty search while keeping ordinary file opening available.
    * [x] K2. Compare tools by readiness, prerequisites and import losses using the assessment from J.
    * [x] K3. Show local evidence for each recommendation and return keyboard focus to the comparison.
    * [x] K4. Preserve the comparison after installation and test recovery, keyboard navigation and enlarged text.
* [x] L. Run at least 20 recommendation scenarios and report changes in suitability, coverage and explanations against the baseline.

## Recently Completed

* [x] complete evidence-based PDF capability discovery (2026-12-24):
    * [x] add documented records for all 25 PDF claims, tested records for verified operations, and `catalog evidence`, `catalog coverage`, and `catalog research` text/JSON reports;
    * [x] add 11 deterministic PDF fixtures with independent expectations and a bounded `capabilities verify` check for Poppler, Ghostscript, QPDF, and OCRmyPDF;
    * [x] add local capability discovery with XDG cache invalidation on component changes and bounded PDF inspection with honest partial observations;
    * [x] add recommendation comparisons and assessments, the GTK task search, readiness/loss rows, inline evidence, install-return focus, and a 21-scenario baseline report.

* [x] centralize capability actions and intents (2026-12-24):
    * [x] add `sources/data/capability-actions.json` with the seven intents and 15 PDF actions, including labels, inputs, outputs, dependencies, conversion losses, and separate-output markers;
    * [x] validate action and intent references, remove the hard-coded action labels, and share the central intent vocabulary with `--intent`;
    * [x] test the vocabulary, action reuse across compatible formats, unknown action rejection, and the command-line override.

* [x] define and validate capability evidence records (2026-12-24):
    * [x] add `sources/data/capability-evidence.json` with two sources for Poppler text extraction and schema validation in `sources/catalog/capability_evidence.cpp`;
    * [x] reject duplicate record IDs, orphaned claims, invalid outcomes, missing fields, and unsupported test badges while keeping curated claims valid;
    * [x] test evidence parsing and validation in the capability evidence unit test and `filetype catalog validate`.

* [x] add “What can I do?” to the chooser for formats with recorded actions (2026-12-24):
    * [x] compare tools by task, show import requirements, and keep expanded tasks open after refreshing;
    * [x] test the annotation and text recognition groups for a PDF and their absence for a PNG under Xvfb.

* [x] list actions and compare tools with `filetype apps` (2026-12-24):
    * [x] group exact format matches by action, with installed tools first and direct support ahead of imports within each group;
    * [x] test PDF tasks, installed-only results, other formats, and invalid filters in the command-line test.

* [x] record 25 capabilities across 17 PDF tools (2026-12-24):
    * [x] describe direct support, import steps, and limitations for 15 actions;
    * [x] validate the MIME type, action, support, evidence and description in each catalog record.

* [x] surface role, usefulness, and reasons in the `apps` and `identify` text output (2026-12-24):
    * [x] show the role label and usefulness for each ranked application, mirroring the chooser badges;
    * [x] show the first reasons for each application, as the chooser shows the first two;
    * [x] test in the command-line test that the role and a reason appear for a ranked application.

* [x] add an `--intent` option that re-ranks installed and available applications by the user's intent (2026-12-24):
    * [x] accept `view`, `edit`, `run`, `convert`, `inspect`, `extract`, and `manage`, and reject other values as a usage error;
    * [x] apply the intent to installed applications as well as catalog matches, so a default or registered auxiliary tool does not outrank a tool that fits the intent;
    * [x] test in the command-line test that a view intent ranks a viewer above a converter and a run intent ranks a runner above a viewer.

* [x] record per-kind usefulness and a focused-versus-general scope for catalog entries (2026-12-24):
    * [x] replace the single global usefulness label with usefulness that can vary by the kind an entry handles, keeping the existing values valid;
    * [x] record whether an entry is a focused tool for a kind or a general tool that also handles it;
    * [x] validate the new fields in `filetype catalog validate` and test a focused entry ranking above a general one for the same kind.

* [x] add an intent test matrix across categories (2026-12-24):
    * [x] cover view, edit, run, convert, inspect, extract, and manage intents for the main categories with installed and catalog applications;
    * [x] assert that the top-ranked application fits the intent and that auxiliary tools stay below open-capable tools for view and edit intents;
    * [x] run the matrix under `make test` so a ranking change that breaks an intent is caught.

* [x] give the missing-argument errors for `choose`, `handle`, `catalog search`, and `catalog show` a fix (2026-12-24):
    * [x] add an example command to each `a FILE is required`, `a QUERY is required`, and `an ID is required` message;
    * [x] test each message names its fix in the command-line test.

* [x] reject stray positional arguments to `doctor`, `version`, and `catalog-export` (2026-12-24):
    * [x] name the stray argument and show the command's valid form, as `types` and `about-history` already do;
    * [x] test a stray argument for each command, including one after `--`, in the command-line test.

* [x] reject extra positional arguments to `apps`, `open`, `choose`, and `handle` (2026-12-24):
    * [x] report the first extra argument and show how to pass one FILE, before opening or launching anything;
    * [x] test each command with two files, including a second file after `--`, in the command-line test.

* [x] report extra arguments to `catalog stats`, `validate`, `show`, and `search` (2026-12-23):
    * [x] identify the first extra argument and explain how to correct the command;
    * [x] test all four actions and verify that a quoted search finds the expected application.

* [x] reject stray arguments to `catalog-enrich` and its `catalog enrich` alias (2026-12-23):
    * [x] show how to select a catalog and where to put options;
    * [x] verify that a misplaced `--dry-run` triggers no requests and leaves the catalog unchanged.

* [x] distinguish a handler installation preview from an actual change (2026-12-23):
    * [x] describe planned defaults in text and JSON and confirm that a dry run made no changes;
    * [x] test previews, completed replacements, and an install without defaults or the Nautilus extension.

* [x] reject extra handler arguments before installing or removing the handler (2026-12-23):
    * [x] check every argument before running the requested action;
    * [x] test multiple actions and a misplaced `--dry-run` after `--` in the sandbox.

* [x] reject unexpected positional arguments to `about-history` and `types` (2026-12-23):
    * [x] report the argument and show a valid command before reading types or clearing history;
    * [x] test extra arguments before and after `--` and verify that rejected commands preserve history.

* [x] reject `about-history --clear` with `--limit` (2026-12-23):
    * [x] explain that clearing removes every entry and that the rejected command left history unchanged;
    * [x] check the history file byte for byte with both option orders and an explicit limit of zero.

* [x] decode escaped percent signs during desktop application discovery (2026-12-23):
    * [x] use the launcher's field expansion when reading the executable name;
    * [x] test a quoted executable path with a space and `%`, a leading `%`, and repeated escapes under `env -S`.

* [x] preserve literal `{file}` and `{icon}` arguments in desktop commands (2026-12-23):
    * [x] expand percent codes directly after splitting the command into arguments;
    * [x] test quoted braces alongside `%%f`, `%f`, and `%i` in one command.

* [x] pass the desktop entry path for `%k` in an `Exec` line (2026-12-23):
    * [x] expand the path after splitting arguments so spaces stay inside one argument;
    * [x] test standalone and embedded `%k`, literal `%%k`, and a template without a source path.

* [x] keep desktop entries without an `Exec` command unavailable (2026-12-23):
    * [x] require a launch command even when `TryExec` succeeds;
    * [x] test an entry with `TryExec=/bin/true` and no `Exec` key.

* [x] keep JSON number formatting independent of the locale (2026-12-23):
    * [x] use the classic locale for JSON output and reuse it when converting a numeric member to text;
    * [x] test integers and fractions under a locale with decimal commas and digit grouping.

* [x] read representable subnormal JSON numbers (2026-12-23):
    * [x] use `std::from_chars` to accept tiny values and reject numbers that underflow to zero;
    * [x] test that positive and negative subnormal values survive a JSON round trip.

* [x] pass the application name for `%c` in an `Exec` line (2026-12-23):
    * [x] expand `%c` to the name as one argument, so the option before it does not take the file name instead;
    * [x] test a name with a space in the desktop application unit test.

* [x] report `permission denied` from `apps` and `open` (2026-12-23):
    * [x] name the real cause when the directory of a file cannot be searched, instead of `no such file`;
    * [x] test both commands in the command-line test.

* [x] mark the default application in the `apps` and `identify` tables (2026-12-23):
    * [x] print `default` in the Status column for the application that opens the file by default;
    * [x] test the row in the command-line test.

* [x] let an association in one `mimeapps.list` override the files after it (2026-12-23):
    * [x] keep an application the user added when a later file removes it, and hide one the user removed when a later file adds it;
    * [x] test both orders in the desktop application unit test.

* [x] write a handler entry that GNOME can load from any program path (2026-12-23):
    * [x] escape the quoted `Exec` value as a desktop entry string, so a path with `$`, a backquote, a double quote, or a backslash is valid;
    * [x] test the value, and its round trip through the desktop entry parser, in the desktop integration unit test.

* [x] restore the user's `mimeapps.list` entries exactly on uninstall (2026-12-23):
    * [x] record the whole entry that each default replaced, so a list of applications keeps every name and a system default is not copied into the user's file;
    * [x] test a list entry and a system-only default in the handler install test.

* [x] uninstall the handler completely after its manifest is lost or damaged (2026-12-23):
    * [x] say that the manifest is damaged, and that installing again repairs it, instead of `nothing to uninstall`;
    * [x] never record the handler as the previous default, and never back up its own files as the user's;
    * [x] on uninstall, clear every default in the user's `mimeapps.list` that still names the handler;
    * [x] test a damaged manifest through status, uninstall, install, and uninstall in the handler install test.

* [x] show the default application that GIO chooses (2026-12-23):
    * [x] read the line `Default application for “TYPE”: ID` that `gio mime` prints, in the C locale, so a type with no `mimeapps.list` entry still shows its default;
    * [x] test the answers of a `gio` program with and without a default in the desktop application unit test.

* [x] omit the double slash from `scan` paths (2026-12-23):
    * [x] drop trailing slashes from a scan directory, and join names below `/` with one slash;
    * [x] test a directory with trailing slashes in the command-line test.

* [x] name the file, not an empty extension, in identification reasons (2026-12-23):
    * [x] say `The name Makefile means text/x-makefile.` when the whole name matched, instead of `The name ends in .`;
    * [x] test both forms in the identifier unit test.

* [x] keep the chooser safe when an About page closes during its link checks (2026-12-23):
    * [x] hold the link and status widgets from the main thread until the checks finish, and release them there;
    * [x] test an About page replaced during its checks in the GTK chooser test.

* [x] keep the chooser safe when the install dialog closes during an install (2026-12-23):
    * [x] forget the dialog's widgets when its window is destroyed, and let the running install finish and refresh the chooser;
    * [x] test a dialog closed before its install finishes in the GTK chooser test.

* [x] open the right file when its name contains `{icon}` or `{file}` (2026-12-23):
    * [x] expand the icon and file placeholders of an `Exec` line in one pass, so text from the file name is never expanded again;
    * [x] test both names in the desktop application unit test.

* [x] keep the working default when a `mimeapps.list` entry names several applications (2026-12-23):
    * [x] use the first listed application that is installed and runnable, across the `mimeapps.list` files, so `handler install` does not replace a default that works;
    * [x] test a missing first entry with a working second entry, in one file and across two files, in the desktop application unit test and the handler install test.

* [x] identify a file that cannot be read by its name (2026-12-23):
    * [x] report `permission denied` from the libmagic probe instead of taking the message `regular file, no read permission` as a MIME type, and refuse any other `file` answer that is not a MIME type;
    * [x] test an unreadable file, with and without an extension, and a `file` program that answers with a message, in the identifier unit test.

* [x] normalize the discovered catalog path (2026-12-23):
    * [x] pass the catalog path found beside the executable through `util::path_normalize`, so `..` segments do not appear in reports;
    * [x] test in the catalog-enrich test that a `--status` run without `--catalog` reports a `path` with no `/../` segment.

* [x] list each top-level command on its own line in `filetype --help` (2026-12-23):
    * [x] print one command per line with its one-line purpose, and print an example after the list;
    * [x] test in the command-line test that `filetype --help` names every command on its own line and exits 0.

* [x] define the enrichment terms in the glossary (2026-12-23):
    * [x] add enrichment, batch, check state, and status report to `prompts/common/03-glossary.md`, in the same change that uses them;
    * [x] no test applies: the glossary is descriptive and states no rule.

* [x] show the catalog size and age in `make status` (2026-12-23):
    * [x] add one block to `scripts/status.sh` from `catalog-enrich --status`, and print `catalog: not built` when the binary is absent;
    * [x] test in the status test that the catalog block appears in both states.

* [x] give `identify`, `apps`, `open`, and `scan` usage errors a fix (2026-12-23):
    * [x] add the fix to each `is required` and `cannot be combined` message in those commands, such as `Pass a FILE, for example: filetype identify notes.txt`;
    * [x] test in the command-line test that each of those messages contains its fix.

* [x] state the target and the fix in catalog read and write errors (2026-12-23):
    * [x] reword the read and write failures as `Could not read the catalog PATH.` and `Could not write the catalog PATH.`, each followed by the fix;
    * [x] test in the catalog-enrich test that a missing catalog file produces the read message with `--catalog` named as the fix.

* [x] make `catalog-enrich` usage errors name the valid values and the fix (2026-12-23):
    * [x] for `--workers`, `--limit`, `--older-than`, and `--source`, state the accepted values and an example fix in the message on standard error, keeping exit status 2;
    * [x] test in the catalog-enrich test that the `--older-than` error lists day, week, month, and any, and that the `--limit 0` error names `--limit 50` as a fix.

* [x] give `catalog-enrich` its own help text (2026-12-23):
    * [x] print the usage, every option with its default, and one example for `filetype catalog-enrich --help`, instead of the global usage line;
    * [x] test in the catalog-enrich test that `--help` exits 0 and names `--status`, `--limit`, `--older-than`, `--workers`, and `--state`.

* [x] clamp CSI parameters in the install output writer (2026-12-23):
    * [x] stop accumulating a `parse_csi_parameters` digit run past 1000000, keeping the cursor moves away from the integer limits;
    * [x] test a parameter that wraps the 32-bit range in the chooser output overwrite self-test.

* [x] omit the bare dot in the chooser name row (2026-12-23):
    * [x] format the Why-page Name row through `extension_row_value`, mirroring the command-line output for extensionless glob matches;
    * [x] test the extensionless, known, unknown, and empty rows in the chooser name row self-test.

* [x] let the install output be scrolled back (2026-12-23):
    * [x] follow the bottom only while the view is at it, so a scroll-up survives new output and a cleared buffer follows again;
    * [x] test a scroll-up, new output while scrolled up, resume-following, and a cleared buffer in the chooser output scroll self-test.

* [x] report permission-denied scan roots distinctly (2026-12-23):
    * [x] tell an `EACCES` or `EPERM` stat failure of a scan root from a missing path;
    * [x] test an untraversable scan root in the command-line test.

* [x] keep single-dash `-` as a file operand in `identify` (2026-12-23):
    * [x] only skip dash-prefixed arguments of length 2 or more before `--` in `command_identify`, matching `options_are_known`;
    * [x] test `filetype identify -` reports the missing `-` path instead of a usage error in the command-line test.

* [x] avoid printing a bare dot for extensionless glob matches (2026-12-23):
    * [x] check `!o_id.o_extension.s_suffix.empty()` before formatting `.<suffix> -> <mime>` in `print_recommendation`;
    * [x] test `filetype identify --apps` on an extensionless matched fixture in the command-line test.

* [x] emit JSON output from `version --json` (2026-12-23):
    * [x] output a schema-wrapped JSON object with `program`, `version`, `build_counter`, and `line` when `--json` is passed to `version`;
    * [x] test `filetype version --json` and `filetype --json version` in the command-line test.

* [x] skip value-taking options when dispatching `catalog enrich` (2026-12-23):
    * [x] advance past the value token of `catalog-enrich` value options before looking for the `enrich` positional argument;
    * [x] test `filetype catalog --source debian enrich` in the command-line test.

* [x] prepend global `--json` before subcommand arguments (2026-12-23):
    * [x] insert global `--json` at the front of `o_rest` so it is not placed after `--` and treated as a filename;
    * [x] test `filetype --json identify -- -dash-sample.txt` in the command-line test.

* [x] repair `make catalog-export` (2026-12-23):
    * [x] drop the copy of `catalog-stats.json` onto itself, which always failed, because the build already writes the report;
    * [x] no test applies: the target only calls the build, which the suite covers.

* [x] retry catalog-enrichment fetches that never got an answer (2026-12-23):
    * [x] record a check only when the site answered (a page, or HTTP 404 or 410), list the other entries as `unreachable` in the report, and fail when `curl` is absent;
    * [x] test an unreachable site, a missing page, and an absent `curl` in the catalog-enrich test.

* [x] read escaped Flathub homepages (2026-12-23):
    * [x] match `\"homepage\":\"…\"` and `\/` in embedded page data, decode XML entities in links, and drop a homepage the catalog would reject;
    * [x] test escaped, slash-escaped, entity-encoded, and hostless homepages in the About links unit test.

* [x] pass absolute file paths to launched applications (2026-12-23):
    * [x] resolve the path in `launch_application` and `open_as_text`, so a file name starting with a dash is not read as an option;
    * [x] test a dash-prefixed relative file in the command-line test and the text fallback in the desktop integration unit test.

* [x] apply the `run_command` timeout after a child closes its output (2026-12-23):
    * [x] keep the deadline while waiting for the child to exit, and kill it when the deadline passes;
    * [x] test a sleeping child with closed output and a one-second timeout in the process unit test.

* [x] let `run_command` work with descriptors above `FD_SETSIZE` (2026-12-23):
    * [x] wait with `poll` instead of `select`;
    * [x] test a command run while more than 1024 descriptors are open in the process unit test.

* [x] keep `run_command` pipes out of concurrent children (2026-12-23):
    * [x] create the pipes with `pipe2` and `O_CLOEXEC` in `run_command` and `spawn_detached`, so one child cannot hold another's output open;
    * [x] test that children started from several threads inherit no extra descriptors in the process unit test.

* [x] report a failed `handler uninstall` as a failure (2026-12-23):
    * [x] exit 1 when a manifest exists but the uninstall fails, and keep exit 3 for a handler that is not installed;
    * [x] test both exit codes in the handler install test.

* [x] print usage for `--help` and `-h` (2026-12-23):
    * [x] print the usage on standard output and exit 0 when either option appears before `--`, without running the command;
    * [x] test the global and subcommand forms in the command-line test.

* [x] reject unknown command-line options (2026-12-23):
    * [x] return a usage error naming the option for every subcommand, so a mistyped `handler install --dry-rnu` cannot perform a real install;
    * [x] test a mistyped option for each subcommand, and that a mistyped dry run writes nothing, in the command-line test.

* [x] document the enrichment workflow (2026-12-23):
    * [x] describe `--status`, `--limit`, `--no-limit`, `--older-than`, `--workers`, and the check state file in `documents/11-application-catalog.md` and the README command table;
    * [x] no test applies: the documentation has no executable behavior, and the option behavior is covered by the items above.

* [x] report interim status during enrichment runs (2026-12-23):
    * [x] extend the per-fetch progress line with the found count, the failed count, and elapsed seconds, and print a line when each batch is written or recorded;
    * [x] test in the catalog-enrich test that the progress lines carry the found count and that the final line reads `checked 6 of 6`.

* [x] allow full concurrency for enrichment with `--workers` (2026-12-23):
    * [x] default to 16 concurrent requests, accept `--workers full` for one request per entry in each batch of 25, and cap a numeric value at 256;
    * [x] test in the catalog-enrich test that `--workers full` reaches six concurrent requests for six candidates and that `--workers 257` is a usage error.

* [x] select entries by the age of their last check with `--older-than` (2026-12-23):
    * [x] select entries never checked or checked more than a day, week (default), or month ago with `--older-than day|week|month`, and every eligible entry with `--older-than any`;
    * [x] test in the catalog-enrich test that a preset check time within the window is skipped, and an older one is selected, for each threshold.

* [x] limit how many entries one enrichment run checks (2026-12-23):
    * [x] check at most 50 entries by default, accept `--limit N` for another positive count, and accept `--no-limit` to check every eligible entry;
    * [x] test in the catalog-enrich test that `--limit 2` selects two candidates, `--no-limit` selects all of them, and `--limit 0` is a usage error.

* [x] report the size and age of the catalog with `catalog-enrich --status` (2026-12-23):
    * [x] print the entry count, file size, file age, homepages present and missing, and check counts by age (never, within a day, week, month, older), reading only local files;
    * [x] test in the catalog-enrich test that `--status` makes no network request, using a fake `curl` that fails the test if it runs, and that the JSON report has the expected counts.

* [x] record catalog-enrichment checks in a state file, separate from the catalog (2026-12-23):
    * [x] write each checked entry's time and result (`found` true or false) to `paths::cache_dir()/catalog-enrich-checks.json`, overridable with `--state PATH`, saving after each batch and never in dry-run mode;
    * [x] test in the catalog-enrich test that a run where nothing is found leaves the catalog file byte-identical and records every checked entry as not found.

* [x] keep the user informed during `filetype scan` (2026-12-23):
    * [x] print a `checked N files` line to standard error every 100 candidate files;
    * [x] test the progress line for a 150-file scan in the command-line test.

* [x] write catalog enrichment in batches so an interrupted run keeps finished work (2026-12-23):
    * [x] fetch candidates in batches of 25, apply each batch's homepages to the catalog document, and write the catalog after each batch when not in dry-run mode;
    * [x] test that a run over more than one batch writes every found homepage, and that a run stopped after the first batch keeps that batch's homepages, in the catalog-enrich test.

* [x] keep the user informed during catalog enrichment (2026-12-23):
    * [x] print a `checked N of M` line to standard error as each homepage fetch finishes, serialized across workers;
    * [x] test the progress lines for a six-candidate dry run in the catalog-enrich test.

* [x] treat truncated `run_command` output as a failure in its callers (2026-12-23):
    * [x] return no homepage from `fetch_url` in catalog enrichment, no MIME type from the `file` probe, no default from `gio mime`, and an error from the About probe when `b_output_truncated` is set;
    * [x] test an over-limit catalog fetch in the catalog-enrich test: no homepage is found and every candidate is reported as failed.

* [x] resolve dangling symlinks when writing text atomically (2026-12-23):
    * [x] follow each symlink hop with `readlink`, bounded in count, so a dangling link receives the write at its target;
    * [x] test that a dangling symlink gets a regular file at its target path, and that a symlink loop fails, in the text unit test.

* [x] build the child environment before fork in `run_command` (2026-12-23):
    * [x] merge the extra environment in the parent, resolve a bare program name through the merged `PATH`, and pass the environment to `execve`, so the child calls no `setenv`;
    * [x] test an extra environment variable and an extra `PATH` entry reaching a bare program in the process unit test.

* [x] let `run_command` time out a child that does not finish (2026-12-23):
    * [x] accept an optional timeout in seconds; kill an expired child with SIGKILL, set `b_timed_out`, and report status 124;
    * [x] apply a timeout to the `file`, `gio mime`, and `update-desktop-database` calls;
    * [x] test a sleeping child with a one-second timeout in the process unit test.

* [x] cap the output that `run_command` captures (2026-12-23):
    * [x] discard captured output past `util::command_output_limit_bytes` while still draining the pipes, and set `b_output_truncated`;
    * [x] test a child that writes past the limit in the process unit test.

* [x] report the exec failure when `run_command` cannot start a program (2026-12-23):
    * [x] report `cannot execute <program>: <strerror>` in `s_error` through a close-on-exec pipe, as `spawn_detached` does;
    * [x] test the missing-program error text in the process unit test.

* [x] flush atomic writes to disk before renaming them (2026-12-23):
    * [x] call `fsync` on the temporary file before `rename` in `write_text_atomic`;
    * [x] no regression test applies: the durability effect is not observable without a crash, so the existing text unit test covers the content path.

* [x] keep symlink targets when writing text atomically (2026-12-23):
    * [x] resolve a symlinked destination to its real path before the temporary file and rename, so the link survives;
    * [x] test that a symlinked destination stays a link and its target receives the new text in the text unit test.

* [x] reject `--mime` combined with FILE in `apps` (2026-12-22):
    * [x] return a usage error when both a MIME type and a file operand are present;
    * [x] test the combined options through the command-line test.

* [x] pass an absolute path to `xdg-open` when opening by default (2026-12-22):
    * [x] resolve the relative path with the shared absolute-path helper before the `xdg-open` dry run and spawn;
    * [x] test the resolved `xdg-open` command in the command-line test.

* [x] isolate `run_command` children from the caller's standard input (2026-12-22):
    * [x] redirect the child's stdin to `/dev/null` before exec;
    * [x] test that a child cannot consume the caller's stdin in the process unit test.

* [x] recognize path-form env in desktop Exec parsing (2026-12-22):
    * [x] treat a token equal to `env` or ending in `/env` as the env wrapper in `executable_from_command`;
    * [x] test a `/usr/bin/env` command line in the desktop application unit test.

* [x] normalize `FILETYPE_EXECUTABLE` paths (2026-12-22):
    * [x] pass the expanded absolute `FILETYPE_EXECUTABLE` override through `util::path_normalize`;
    * [x] test a dot-segment `FILETYPE_EXECUTABLE` path in the desktop integration unit test.

* [x] match exact closing tags in AppStream homepage parsing (2026-12-22):
    * [x] check the closing tag name boundary after `</<name>` and detect self-closing tags by their trailing `/` instead of searching the whole tag;
    * [x] test a lookalike `</url-extra>` closing tag and a tag with `/` in an attribute in the desktop application unit test.

* [x] reject trailing bytes inside ZIP central directories (2026-12-22):
    * [x] require the parsed central directory records to end exactly at `u_directory_end`;
    * [x] test a central directory with trailing padding bytes in the clue unit test.

* [x] match `c++` and other punctuated language terms in project-context matching (2026-12-22):
    * [x] replace the unescaped regex in `application_handles_language` with a boundary-aware literal matcher that handles terms like `c++`;
    * [x] test a `c++` project-context bonus in the application catalog unit test.

* [x] require a regular file when checking absolute desktop entry executables (2026-12-22):
    * [x] require `util::path_is_file` alongside `X_OK` for absolute `Exec`/`TryExec` paths in `discover_desktop_entries`;
    * [x] test a directory path as `TryExec` in the desktop application unit test.

* [x] fall back to gio when opening About links (2026-12-22):
    * [x] try `gio open` when `xdg-open` is missing or fails to spawn;
    * [x] test a broken `xdg-open` with a working `gio` in the About links unit test.

* [x] reject deflate streams with trailing data (2026-12-22):
    * [x] reject deflated members whose compressed input has unconsumed bytes after the stream ends;
    * [x] test a deflated ZIP member with and without trailing data in the clue unit test.

* [x] accept valid empty ZIP archives (2026-12-22):
    * [x] recognize an archive that begins with an end-of-central-directory record;
    * [x] test an EOCD-only ZIP archive in the clue unit test.

* [x] allow inline dash-prefixed catalog paths (2026-12-22):
    * [x] track whether an option value came from `--option=value` so inline values starting with a dash are accepted;
    * [x] test `--catalog=-dash-catalog.json` in the catalog-enrich test.

* [x] let an empty Default Applications entry clear lower-priority defaults (2026-12-22):
    * [x] record an explicit empty default in the merged map so later mimeapps files cannot fill it;
    * [x] test a clearing entry ahead of a system default in the desktop application unit test.

* [x] skip empty XDG_CURRENT_DESKTOP segments (2026-12-22):
    * [x] return the first non-empty desktop name instead of only the first colon-separated segment;
    * [x] test a leading empty desktop segment in the paths unit test.

* [x] count unreadable scan directories as errors (2026-12-22):
    * [x] count directory open and directory entry stat failures during scan as errors;
    * [x] test an unreadable scan root in the command-line test.

* [x] reject non-digit glob weights (2026-12-22):
    * [x] require `globs2` weight fields to contain only digits before parsing;
    * [x] test signed weights in the MIME index unit test.

* [x] avoid localized desktop fallback in the C locale (2026-12-22):
    * [x] skip the arbitrary localized-key fallback when no locale candidates exist;
    * [x] test an entry with only a localized name under the C locale in the desktop application unit test.

* [x] skip invalid URLs when collecting About candidates (2026-12-22):
    * [x] validate candidate URLs with the shared HTTP(S) URL check before adding them;
    * [x] test that an invalid catalog homepage is omitted from About candidates in the catalog unit test.

* [x] verify ZIP local header checksums match the central directory (2026-12-22):
    * [x] compare the local header CRC with the central entry unless a data descriptor is used;
    * [x] test a mismatched local header checksum in the clue unit test.

* [x] reject malformed bracketed hosts in About URLs (2026-12-22):
    * [x] clear the parsed host when a bracketed host is unclosed, empty, or has trailing non-port characters;
    * [x] test malformed bracketed host labels and probe rejection in the About links unit test.

* [x] report permission-denied paths in libmagic probes (2026-12-22):
    * [x] inspect the `stat` error in `magic_probe` and report permission denied instead of a missing path;
    * [x] test a permission-denied path in the identifier unit test.

* [x] try the next fallback text editor when spawning fails (2026-12-22):
    * [x] continue through the fallback editor list after a spawn failure and return the last failure only if none start;
    * [x] test a broken `gnome-text-editor` with a working `gedit` in the desktop integration unit test.

* [x] treat a desktop entry with no Exec command as unusable (2026-12-22):
    * [x] start `b_executable_available` as false and only mark entries available when the executable resolves;
    * [x] test a desktop entry without `Exec` in the desktop application unit test.

* [x] require a real host in catalog HTTP URLs (2026-12-22):
    * [x] strip userinfo and parse bracketed or plain hosts so authority-only and port-only URLs are rejected;
    * [x] test userinfo-only, port-only, and valid IPv6 authorities in the catalog unit test.

* [x] verify ZIP local header flags match the central directory (2026-12-22):
    * [x] compare the local header general-purpose flags with the central entry before extracting;
    * [x] test mismatched local header flags in the clue unit test.

* [x] reject out-of-range scan depth and catalog-enrich worker values (2026-12-22):
    * [x] reject `--depth` and `--workers` values above the C++ int range before converting them;
    * [x] test out-of-range depth in the command-line test and out-of-range workers in the catalog-enrich test.

* [x] let the last duplicate Default Applications entry win in the mimeapps editor (2026-12-22):
    * [x] index the last duplicate entry so reads and updates match the mimeapps parser, and remove all duplicate lines when clearing a default;
    * [x] test duplicate Default Applications keys through the mimeapps editor in the desktop integration unit test.

* [x] preserve XDG path entries without trimming whitespace (2026-12-22):
    * [x] stop trimming XDG path list entries so relative entries with leading whitespace stay invalid and spaced paths stay intact;
    * [x] test leading-whitespace relative entries and trailing-space absolute entries in the paths unit test.

* [x] escape quotes in generated site HTML (2026-12-21):
    * [x] escape double and single quotes in the shell and awk HTML escaping helpers;
    * [x] test quotes in a document heading and an open TODO item through the condenser test.

* [x] preserve locale modifiers when stripping codesets in desktop localization (2026-12-21):
    * [x] split the `@modifier` before removing the `.codeset` so modifier-qualified candidates survive;
    * [x] test modifier-qualified French desktop names in the desktop application unit test.

* [x] reject ZIP central directories that overlap the end record (2026-12-21):
    * [x] require the central directory to end at or before the end-of-central-directory record;
    * [x] test an end-record directory size that extends into the end record in the clue unit test.

* [x] limit JSON nesting depth (2026-12-21):
    * [x] track container depth in the JSON reader and reject documents nested deeper than 256 levels;
    * [x] test deeply nested arrays in the JSON utility test.

* [x] reject duplicate object keys in JSON parsing (2026-12-21):
    * [x] fail an object member when the key was already defined;
    * [x] test duplicate keys in the JSON utility test.

* [x] use unique temporary names in atomic writes (2026-12-21):
    * [x] create atomic-write temporary files with `mkstemp` instead of a predictable pid-based name;
    * [x] test that a stale temporary symlink does not block or redirect an atomic write in the text utility test.

* [x] verify ZIP local header compression method matches the central directory (2026-12-21):
    * [x] compare the local header method with the central entry before extracting;
    * [x] test a mismatched local compression method in the clue unit test.

* [x] reject overflowing numeric XML character references (2026-12-21):
    * [x] check each numeric character reference digit against the code-point limit before multiplying;
    * [x] test overflowing decimal and hex references in the text utility test.

* [x] reject catalog HTTP URLs with no host (2026-12-21):
    * [x] require a non-empty authority before any path, query, or fragment in `is_http_url`;
    * [x] test hostless homepage and install URLs in the catalog unit test.

* [x] reject MIME types with more than one slash or empty segments (2026-12-21):
    * [x] require exactly one slash in `is_valid_mime` so empty or extra segments are rejected;
    * [x] test multiple-slash and multi-segment MIME values in the MIME index unit test.

* [x] recognize dash-style open TODO bullets in `status.sh` (2026-12-21):
    * [x] match `*` and `-` open bullets with optional indentation in the next-item query;
    * [x] test a dash-style open item through the status test.

* [x] ignore curl stderr warnings when curl exits successfully (2026-12-21):
    * [x] only treat stderr as an error when curl fails to start or exits non-zero;
    * [x] test a successful curl response with a stderr warning in the About links unit test.

* [x] avoid classifying `github.com.evil.example` as a repository host (2026-12-21):
    * [x] require exact forge domains or a non-`gitlab.com.` `gitlab.` prefix instead of broad forge-prefix checks;
    * [x] test lookalike hosts with real forge domains as prefixes in the About links unit test.

* [x] fall back to `xdg-open` when Nautilus cannot start (2026-12-21):
    * [x] try `xdg-open` when spawning Nautilus fails, preserving the Nautilus error only when no fallback exists;
    * [x] test a broken Nautilus with a working `xdg-open` in the desktop integration unit test.

* [x] handle repository paths with spaces in `site-condense` (2026-12-21):
    * [x] read sorted markdown file lists with newline-only splitting in the tree publishers;
    * [x] test the condenser in a temporary repository path containing spaces.

* [x] report curl exit status when curl fails without a stderr message (2026-12-21):
    * [x] treat a non-zero curl exit status as a probe failure and report the exit code when stderr is empty;
    * [x] test a silent non-zero curl exit in the About links unit test.


* [x] verify ZIP local header sizes match the central directory (2026-12-21):
    * [x] compare local compressed and uncompressed sizes with the central entry unless a data descriptor is used;
    * [x] test a mismatched local header size in the clue unit test.

* [x] report permission-denied paths distinctly in file identification (2026-12-21):
    * [x] inspect the `lstat` error and report permission-denied paths as inaccessible instead of missing;
    * [x] test an inaccessible directory path in the identifier unit test.

* [x] skip `env -a` and `--argv0` arguments when finding desktop and shebang programs (2026-12-21):
    * [x] treat `-a` and `--argv0` as option arguments that consume the next token;
    * [x] test `env -a` and `--argv0=` command lines in the desktop application and clue unit tests.

* [x] preserve an existing file mode when writing atomically with the default mode (2026-12-21):
    * [x] reuse the existing target mode when `write_text_atomic` is called with its default 0644 mode;
    * [x] test a 0600 target keeps its mode after an atomic overwrite in the text utility test.

* [x] count non-regular scan roots as skipped (2026-12-21):
    * [x] increment the skipped count when a scan root is neither a regular file nor a directory;
    * [x] test scanning a FIFO root through the command-line test.

* [x] support attached `env -S` split strings (2026-12-21):
    * [x] parse `-S<command>` attached arguments in desktop Exec and shebang resolution;
    * [x] test attached split strings in the desktop application and clue unit tests.

* [x] reject whitespace or control characters in catalog URLs (2026-12-21):
    * [x] share an HTTP(S) URL validator that rejects whitespace and control characters for homepage, About, and install URLs;
    * [x] test whitespace in homepage and About URLs in the application catalog unit test.

* [x] ignore a relative `HOME` in `expand_user` (2026-12-21):
    * [x] require `HOME` to be absolute before using it for tilde expansion, otherwise fall back to the password database;
    * [x] test absolute and relative `HOME` values in the text utility test.

* [x] reject out-of-range glob weights in `globs2` lines (2026-12-21):
    * [x] accept glob line weights only from 0 to 100;
    * [x] test negative and over-100 weights in the MIME index unit test.

* [x] trim catalog desktop IDs and reject empty ones (2026-12-21):
    * [x] trim each catalog desktop ID while parsing and reject an empty value;
    * [x] test trimmed and empty desktop IDs in the application catalog unit test.

* [x] keep trying text editors when the first installed text handler fails to launch (2026-12-21):
    * [x] continue through installed `text/plain` handlers until one produces a launchable command;
    * [x] test an unusable default handler falls through to the next text handler in the desktop integration unit test.

* [x] reject underflowed JSON numbers (2026-12-21):
    * [x] reject a parsed number when `strtod` reports `ERANGE`;
    * [x] test an underflowing exponent in the JSON unit test.

* [x] end CLI tables with a newline (2026-12-21):
    * [x] append a newline in `table_text` and adjust callers that added their own separator;
    * [x] test text `apps` output ends with a newline through the command-line test.

* [x] apply `OnlyShowIn` when `XDG_CURRENT_DESKTOP` is unset (2026-12-21):
    * [x] check `OnlyShowIn` and `NotShowIn` even when the current desktop set is empty;
    * [x] test visibility with an unset desktop in the desktop application unit test.

* [x] handle backslash-CRLF continuations in `shell_split` (2026-12-21):
    * [x] drop quoted and unquoted backslash-CR-LF pairs as line continuations;
    * [x] test quoted and unquoted CRLF continuations in the text utility test.

* [x] reject ZIP members whose local header name differs from the central name (2026-12-21):
    * [x] bounds-check and compare the local header name with the central entry name before extracting;
    * [x] test a mismatched local header name in the clue unit test.

* [x] accept reversed title and href order in Debian homepage extraction (2026-12-21):
    * [x] add patterns matching the homepage title attribute before the href attribute;
    * [x] test reversed attribute order in the About links unit test.

* [x] handle repository paths with spaces in the test runner (2026-12-21):
    * [x] iterate the newline-separated test list with newline-only word splitting;
    * [x] test the runner in a temporary repository path containing spaces.

* [x] replace invalid UTF-8 with U+FFFD when serializing JSON strings (2026-12-21):
    * [x] validate multi-byte sequences during escaping and emit U+FFFD for malformed bytes;
    * [x] test an invalid byte round-trips as the replacement character in the JSON unit test.

* [x] skip the About GET retry after a transport failure (2026-12-21):
    * [x] retry with GET only for retryable HTTP statuses or a zero status without a transport error message;
    * [x] test a failing fake curl is invoked once and its error is preserved in the About links unit test.

* [x] note a missing handler icon in handler status (2026-12-21):
    * [x] add a status note when the manifest and desktop entry exist but the icon is gone;
    * [x] test the missing-icon status note in the desktop integration unit test.

* [x] trim catalog homepage and About URLs when loading (2026-12-21):
    * [x] trim homepage and About URL strings before validating and storing them;
    * [x] test whitespace-padded homepage and About URLs in the application catalog unit test.

* [x] match installed applications by catalog ID in `open --app` (2026-12-21):
    * [x] compare the requested app against the catalog ID of a matched installed application;
    * [x] test opening an installed catalog application by catalog ID through the command-line test.

* [x] set the default icon name for chooser dialogs (2026-12-21):
    * [x] set `filetype-chooser` as the GTK default icon name and check it in the self-test;
    * [x] verify the chooser self-test through the GTK chooser test.

* [x] use a workspace-relative CMake source path in VS Code settings (2026-12-21):
    * [x] replace the absolute home path with `${workspaceFolder}/sources` in the committed VS Code configuration.

* [x] trim catalog install hint values when loading (2026-12-21):
    * [x] trim each install hint value while parsing a catalog application;
    * [x] test a whitespace-padded install hint in the application catalog unit test.

* [x] reject malformed glob weights in MIME package XML (2026-12-21):
    * [x] accept a glob weight only when it is a full integer from 0 to 100;
    * [x] test malformed and valid glob weights in the MIME index unit test.

* [x] reject non-regular files and read errors in text readers (2026-12-21):
    * [x] require regular files before opening text readers and catch stream exceptions;
    * [x] test reading a directory returns an empty failed result in the text utility test.

* [x] normalize `apps --mime` values in CLI output (2026-12-21):
    * [x] normalize the MIME value before building the identification and JSON document;
    * [x] test a mixed-case parameterized MIME value through the command-line test.

* [x] reject encrypted ZIP members during extraction (2026-12-21):
    * [x] check the general-purpose encryption flag before extracting a member;
    * [x] test an encrypted-flag member is refused in the clue unit test.

* [x] pass an absolute path to the file manager when revealing a relative path (2026-12-21):
    * [x] share an absolute-path helper between file URI construction and file-manager reveal;
    * [x] test revealing a relative path through the desktop integration unit test.

* [x] ignore a relative `HOME` value and fall back to the password database (2026-12-21):
    * [x] accept `HOME` only when it is absolute, otherwise resolve the account home directory;
    * [x] test a relative `HOME` value in the paths unit test.

* [x] remove the trailing blank line from multi-file `identify` output (2026-12-21):
    * [x] end each recommendation and plain identification block with one newline and separate multiple files with a blank line;
    * [x] test two-file `identify --no-apps` output ends with a content line.

* [x] preserve the catalog file mode during enrichment writes (2026-12-21):
    * [x] pass the existing catalog file mode to the atomic write;
    * [x] test a 0600 catalog keeps its mode after enrichment in the enrichment test.

* [x] scan XML tags past `>` characters inside quoted attribute values (2026-12-21):
    * [x] find tag ends while skipping quoted attribute values in the AppStream and MIME package parsers;
    * [x] test `>` inside quoted attributes in the desktop application and MIME index unit tests.

* [x] recognize env assignments only when the name is an identifier in shebang lines (2026-12-21):
    * [x] check the name before `=` as an identifier before treating a shebang env token as an assignment;
    * [x] test an executable path containing `=` and a normal assignment in the clue unit test.

* [x] merge duplicate Added and Removed association keys in one mimeapps file (2026-12-21):
    * [x] append association entries for repeated keys while keeping last-wins behavior for defaults;
    * [x] test duplicate Added and Removed association lines in the desktop application unit test.

* [x] accept single-quoted attributes in enrichment homepage extractors (2026-12-21):
    * [x] recognize single-quoted `href` and `title` attributes in the Debian and Flathub extractors;
    * [x] test single-quoted markup in the About links unit test.

* [x] strip a UTF-8 BOM from desktop entry and mimeapps files (2026-12-21):
    * [x] add a shared `strip_utf8_bom` helper and use it when parsing desktop entries, mimeapps lists, and the editable mimeapps file;
    * [x] test BOM-prefixed desktop entry, mimeapps list, and editor files in the unit tests.

* [x] fall back to `xdg-open` when `gio` cannot start (2026-12-21):
    * [x] try `xdg-open` when spawning `gio open` fails, preserving the `gio` error only when no fallback exists;
    * [x] test a broken `gio` with a working `xdg-open` through the command-line test.

* [x] expand `~` in `FILETYPE_EXECUTABLE` (2026-12-21):
    * [x] expand a leading `~` in the executable override before checking it is absolute;
    * [x] test the expanded path in the desktop integration unit test.

* [x] remove a mimeapps backup when the write fails (2026-12-21):
    * [x] unlink the newly created backup when the atomic mimeapps write fails;
    * [x] test a blocked temporary path reports failure and leaves no backup in the desktop integration unit test.

* [x] normalize the MIME types override path (2026-12-21):
    * [x] normalize the absolute `FILETYPE_MIME_TYPES_FILE` path before returning it;
    * [x] test a path containing a dot segment in the paths unit test.

* [x] decode numeric XML character references in XML text (2026-12-21):
    * [x] move XML unescaping into the text utility and decode decimal, hexadecimal, and named references in one pass;
    * [x] test named, numeric, hexadecimal, and unknown references in the text utility test.

* [x] strip XML comments when parsing AppStream metainfo files (2026-12-21):
    * [x] remove XML comments before scanning metainfo XML tags;
    * [x] test a commented-out homepage URL is ignored in the desktop application unit test.

* [x] handle backslash-newline continuations in `shell_split` (2026-12-21):
    * [x] drop an unquoted backslash-newline pair instead of storing the newline;
    * [x] test a continued word in the text utility test.

* [x] escape `TryExec` values in generated desktop entries (2026-12-21):
    * [x] escape backslashes and control characters in the `TryExec` value;
    * [x] test backslash and newline escaping in the desktop integration unit test.

* [x] preserve JSON number precision when serializing (2026-12-21):
    * [x] write fractional numbers with `max_digits10` significant digits;
    * [x] test a high-precision number round-trips through the JSON unit test.

* [x] report a usage error for an unmatched `--app` on an unhandled file (2026-12-21):
    * [x] report the unmatched application name and exit with the usage status before the unhandled-file branch;
    * [x] test an unmatched `--app` against an unhandled fixture through the command-line test.

* [x] validate the EOCD comment length when locating the ZIP end record (2026-12-21):
    * [x] accept an end-of-central-directory candidate only when its declared comment length reaches the end of the file;
    * [x] test a comment containing a fake EOCD signature in the clue unit test.

* [x] match `--app` desktop IDs case-insensitively (2026-12-21):
    * [x] compare the lowercased desktop ID alongside names and identifiers;
    * [x] test an uppercase desktop ID through the command-line open path.

* [x] trim whitespace around desktop `Categories` entries (2026-12-21):
    * [x] trim each semicolon-separated category before storing it on the discovered application;
    * [x] test a spaced category in the desktop application unit test.

* [x] reject invalid UTF-8 bytes in parsed JSON strings (2026-12-21):
    * [x] validate multi-byte sequences for continuation bytes, overlong forms, surrogates, and the code-point ceiling;
    * [x] test valid raw UTF-8 and malformed sequences in the JSON unit test.

* [x] reject multi-disk and mismatched-entry ZIP archives (2026-12-21):
    * [x] reject non-zero disk numbers and a disk entry count that differs from the total entry count in the EOCD record;
    * [x] test multi-disk and count-mismatch archives in the clue unit test.

* [x] avoid claiming install or uninstall success when the handler operation failed (2026-12-21):
    * [x] print a failure heading and notes instead of the success summary when install or uninstall returns not ok;
    * [x] test failed text-mode install and uninstall output in the handler install test.

* [x] dispatch the `catalog enrich` alias when options precede `enrich` (2026-12-21):
    * [x] find the first positional argument before dispatching the catalog enrich alias;
    * [x] test `catalog --json enrich` through the command-line test.

* [x] expand `~` in `catalog-enrich --catalog` paths (2026-12-21):
    * [x] expand a leading `~` in the resolved catalog path before reading or reporting it;
    * [x] test a quoted `~/...` catalog path in the enrichment test.

* [x] strip a trailing dot from About URL hosts (2026-12-21):
    * [x] remove one trailing dot from a parsed host so absolute domain names match categories and labels;
    * [x] test trailing-dot hosts in the About links unit test.

* [x] escape control characters when quoting desktop `Exec` arguments (2026-12-21):
    * [x] quote and escape newline, carriage return, and tab characters as desktop escape sequences;
    * [x] test newline and tab quoting in the desktop integration unit test.

* [x] preserve backslashes before ordinary characters inside double quotes in `shell_split` (2026-12-21):
    * [x] treat backslash as an escape inside double quotes only before `"`, `\`, `$`, `` ` ``, and newline;
    * [x] test literal backslash and escaped quote cases in the text utility test.

* [x] skip duplicate URLs in About availability checks (2026-12-21):
    * [x] track seen URLs in `find_first_available` so repeated entries are probed once;
    * [x] test duplicate failing URLs with a fake curl in the About links unit test.

* [x] normalize XDG path values before use (2026-12-21):
    * [x] normalize absolute `HOME`, XDG home, and XDG directory-list entries so duplicates and trailing slashes collapse;
    * [x] test trailing slashes and duplicate directory entries in the paths unit test.

* [x] preserve existing file modes in `mimeapps.list` edits and backup restore (2026-12-21):
    * [x] reuse the existing file mode for mimeapps writes, backup copies, and restored backups;
    * [x] test a 0600 mimeapps file stays 0600 across install and uninstall and a restored desktop entry keeps its mode.

* [x] reject malformed `--mime` values in `apps` and `types` (2026-12-21):
    * [x] validate the MIME syntax with `is_valid_mime` before use and return a usage error on failure;
    * [x] test a malformed MIME value through both command-line commands.

* [x] honor `--installed-only` in JSON application listings (2026-12-21):
    * [x] clear the available application list in the JSON document when `--installed-only` is set;
    * [x] test the filtered JSON document through the command-line test.

* [x] reject combined `--mime` and `--ext` options in `types` (2026-12-21):
    * [x] return a usage error when both `--mime` and `--ext` are present;
    * [x] test the combined options through the command-line test.

* [x] omit query and fragment text from About link labels (2026-12-21):
    * [x] truncate the parsed path before `?` or `#` before trimming trailing slashes;
    * [x] test path, root, query, and fragment labels in the About links unit test.

* [x] include the byte offset in JSON trailing-content errors (2026-12-21):
    * [x] report the reader position in the trailing-content parse error;
    * [x] test the offset text in the JSON unit test.

* [x] parse quoted `env -S` shebang interpreters (2026-12-21):
    * [x] split shebang arguments like shell words and resolve `-S` and `--split-string=` command strings;
    * [x] test quoted `env -S` and inline split-string shebang lines in the clue unit test.

* [x] identify FIFOs and other special files without invoking libmagic (2026-12-21):
    * [x] report FIFO, socket, character-device, and block-device paths from the filesystem witness;
    * [x] classify special files and test a FIFO in the identifier unit test.

* [x] support inline `env --split-string=...` desktop commands (2026-12-21):
    * [x] share the split-string token parser between `-S` and `--split-string=...`;
    * [x] test an inline `--split-string=` command in the desktop application unit test.

* [x] treat only `GNOME` and `GNOME-` desktop names as GNOME (2026-12-21):
    * [x] add the `gnome` desktop name only for `GNOME` and `GNOME-`-prefixed names;
    * [x] test `GNOME-Classic` matches and `GNOMEish` does not in the desktop application unit test.

* [x] keep unknown link categories in About groups (2026-12-21):
    * [x] append groups for categories outside the preferred order after the known categories;
    * [x] test a custom category link is preserved in the About links unit test.

* [x] normalize paths before building file URIs (2026-12-21):
    * [x] pass the absolute path through `path_normalize` before percent-encoding it;
    * [x] test a relative path with a `..` component produces a normalized `gio open` URI.

* [x] ignore directory entries when searching `PATH` for executables (2026-12-21):
    * [x] require a regular executable file in `find_in_path` for both explicit paths and `PATH` candidates;
    * [x] test a directory named like a program is ignored and a regular executable is found.

* [x] reject non-regular files in the bounded ZIP loader (2026-12-21):
    * [x] require the bounded ZIP loader's path to be a regular file before reading it;
    * [x] test a directory path is rejected in the clue unit test.

* [x] require `xdg-open` before offering a download install command (2026-12-21):
    * [x] return no install command for a download when `xdg-open` is absent from `PATH`;
    * [x] test the missing-`xdg-open` case in the application catalog unit test.

* [x] reject conflicting CLI flags for `identify` and `open` (2026-12-21):
    * [x] reject `--apps` with `--no-apps` and `--default` with `--app` as usage errors;
    * [x] test both combinations through the command-line test.

* [x] fail uninstall and keep the manifest when a backup cannot be restored (2026-12-21):
    * [x] mark uninstall as failed on a restore error and keep the manifest and backup directory for recovery;
    * [x] test a restore failure through the desktop integration unit test.

* [x] preserve curl failure messages in About probe errors (2026-12-21):
    * [x] keep the message after the status line when curl fails with status zero instead of replacing it with `HTTP status 0`;
    * [x] test a missing curl reports `curl is not available` in the About links unit test.

* [x] fall back to the account home directory when `HOME` is unset (2026-12-21):
    * [x] resolve the home directory from the password database when `HOME` is empty or absent;
    * [x] test the fallback in the paths unit test.

* [x] resolve `env -S` command strings in desktop `Exec` parsing (2026-12-21):
    * [x] split the argument after `-S` or `--split-string` and skip its assignments and options to find the executable;
    * [x] test `env -S` command lines with options and a leading assignment in the desktop application unit test.

* [x] reject About probe URLs with whitespace or control characters (2026-12-21):
    * [x] treat any byte at or below space, or DEL, as an invalid URL before probing or recording history;
    * [x] test URLs containing a space or newline are refused without changing history.

* [x] clamp the About probe curl timeout (2026-12-21):
    * [x] pass at least one second to `curl --max-time` for sub-second or negative timeouts;
    * [x] test a 0.5-second probe with a fake curl in the About links unit test.

* [x] report detached-process exec failures (2026-12-21):
    * [x] pass an exec error pipe with close-on-exec so the parent learns when `execvp` fails and returns no pid;
    * [x] test spawning a nonexistent program fails with an error in the process unit test.

* [x] reject missing or empty `--catalog` values in `catalog-enrich` (2026-12-21):
    * [x] return a usage error when `--catalog` is empty or followed by another option;
    * [x] test both rejected forms through the catalog enrichment test.

* [x] ignore XML comments when parsing MIME package files (2026-12-21):
    * [x] strip XML comments before scanning package files for MIME type declarations;
    * [x] test a commented-out `mime-type` element is not loaded in the MIME index unit test.

* [x] match XML attribute names exactly in AppStream homepage parsing (2026-12-21):
    * [x] parse tag attributes by name instead of searching for an attribute substring;
    * [x] test a `nottype="homepage"` attribute is ignored in the desktop application unit test.

* [x] drop unknown percent field codes from desktop `Exec` command lines (2026-12-21):
    * [x] remove unrecognized `%` field codes after expanding the known ones, preserving `%%` literals;
    * [x] test an unknown `%x` code and a literal `%%` percent in the desktop application unit test.

* [x] remove handler backup files during uninstall (2026-12-21):
    * [x] preserve the mimeapps backup reference across reinstalls, delete backups after restore or when the original exists, and sweep the backup directory on uninstall;
    * [x] test the manifest keeps the backup reference after reinstall and the backup directory is gone after uninstall.

* [x] reject `scan --depth` values below `-1` (2026-12-21):
    * [x] accept `-1` for unlimited depth and return a usage error for smaller values;
    * [x] test both values through the command-line test.

* [x] parse bracketed IPv6 hosts in About URLs (2026-12-21):
    * [x] keep a bracketed host intact instead of truncating it at the first colon;
    * [x] test bracketed IPv6 URL labels in the About links unit test.

* [x] match only exact `mime-type` tags when parsing MIME package XML (2026-12-21):
    * [x] require a tag name boundary after `<mime-type` so lookalike elements are ignored;
    * [x] test a `<mime-type-extra>` element is not loaded in the MIME index unit test.

* [x] reject shebang interpreter names that only share a Python prefix (2026-12-21):
    * [x] accept `python` and `pypy` names only when the remainder is digits or dots;
    * [x] test `python3.11`, `pythonista`, and `pypyfoo` in the clue unit test.

* [x] return `/` from `basename` for root paths (2026-12-21):
    * [x] keep the root slash instead of returning an empty name for `/` and repeated slashes;
    * [x] test root, repeated-slash, file, and empty paths in the text utility test.

* [x] reject missing or empty option values for `--mime`, `--ext`, and `--app` (2026-12-21):
    * [x] treat an empty value or a following option as a usage error in `apps`, `open`, and `types`;
    * [x] test each rejected option form through the command-line test.

* [x] decode XML entities in AppStream homepage URLs (2026-12-21):
    * [x] unescape the standard XML entities in AppStream id and URL text;
    * [x] test a homepage URL containing `&amp;` in the desktop application unit test.

* [x] strip query and fragment from the About URL host (2026-12-21):
    * [x] split the authority at `/`, `?`, or `#` and keep only a slash-prefixed path;
    * [x] test query-only and fragment-only URLs in the About links unit test.

* [x] report About history save failures when clearing history (2026-12-21):
    * [x] return the write result from `save_history` and make `about-history --clear` fail with a message when the history cannot be written;
    * [x] test the failure through the About links unit test and the command-line test.

* [x] create `write_text_atomic` temporary files exclusively (2026-12-21):
    * [x] open the temporary file with `O_EXCL` and `O_NOFOLLOW`, reject a zero-length write, and check `fchmod` and `close`;
    * [x] test a pre-existing symlink at the temporary path does not overwrite its target, and test empty and non-empty writes.

* [x] reject stored ZIP members with mismatched sizes (2026-12-21):
    * [x] require a stored member's compressed and uncompressed sizes to agree before extraction;
    * [x] test a corrupted stored member size through the ZIP reader in the clue unit test.

* [x] guard JSON integer conversion against non-finite and out-of-range numbers (2026-12-21):
    * [x] return the fallback from `as_int` when the number is not finite or lies outside the 64-bit integer range;
    * [x] run the JSON utility unit test through a shell test wrapper in the suite;
    * [x] test huge, negative, and NaN numbers through the JSON unit test.

* [x] append the file operand to `Exec` lines without a file field code (2026-12-21):
    * [x] detect the `%f`, `%F`, `%u`, and `%U` file placeholders instead of treating any percent sign as one;
    * [x] test an icon-only `Exec` line through the command-line open path.

* [x] resolve desktop `Exec` shell executables (2026-12-21):
    * [x] treat a leading `sh` or `bash` command as the executable instead of skipping to its option argument;
    * [x] test `sh -c` and `env bash -c` command lines in the desktop application unit test.

* [x] stop global option scanning at `--` (2026-12-21):
    * [x] end the global `--version` scan at the `--` marker so later operands stay file names;
    * [x] test `identify -- --version` through the command-line test.

* [x] skip recording invalid URLs in About probe history (2026-12-21):
    * [x] leave history unchanged when `check_about_urls` probes a non-HTTP(S) URL;
    * [x] test the callback result and unchanged history for an invalid URL.

* [x] validate `catalog-enrich --source` (2026-12-21):
    * [x] accept only `flathub` and `debian` and reject a missing source value;
    * [x] test both rejection paths through the enrichment test.

* [x] skip symlinked directories during desktop-entry discovery (2026-12-21):
    * [x] use `lstat` to avoid recursing through directory symlinks while still accepting symlinked desktop files;
    * [x] test a directory symlink cycle terminates and discovers the real and symlinked entries.

* [x] report `mimeapps.list` save failures (2026-12-21):
    * [x] give the mimeapps editor a checked save path covering backup and write failures;
    * [x] test install and uninstall save failures preserve the manifest and desktop entry where appropriate.

* [x] trim whitespace around `mimeapps.list` association values (2026-12-21):
    * [x] trim each semicolon-separated desktop ID before storing defaults, added associations, and removed associations;
    * [x] test spaced association entries through defaults and added and removed handler discovery.

* [x] expand the desktop `Exec` `%i` field code (2026-12-21):
    * [x] replace `%i` with `--icon ICON` when the desktop entry has an icon, preserving the empty-icon behavior;
    * [x] test both direct command construction and installed-application command generation.

* [x] report catalog enrichment write failures (2026-12-21):
    * [x] fail enrichment when the updated catalog cannot be written atomically;
    * [x] test a read-only catalog directory refuses the write without changing the file.

* [x] validate catalog handle fields and values (2026-12-21):
    * [x] reject unknown `handles` fields and empty handle lists, and validate raw extension entries and MIME patterns;
    * [x] test unknown fields, empty lists, invalid MIME patterns, and leading-dot extensions in the catalog unit test.

* [x] report handler install failures (2026-12-21):
    * [x] check backup, desktop-entry, icon, Nautilus, and manifest writes and return a failed result with the reason;
    * [x] cover write, backup, and manifest failure paths in the desktop integration unit test.

* [x] exclude `Hidden=true` desktop entries (2026-12-21):
    * [x] track desktop IDs as entries are resolved and let a hidden user entry suppress the system entry without appearing in the index;
    * [x] test that a name-less hidden override removes the system entry from discovery.

* [x] run test working directories under `tests.out/<test-name>/` (2026-12-21):
    * [x] create the sandbox and unit-test temporary roots under the test's own `tests.out` directory and export `FILETYPE_TEST_DIR`, with `TMPDIR` inside the sandbox;
    * [x] remove working directories only on success so failing runs stay inspectable, and adapt the unit tests and shell wrappers.

* [x] classify About URLs by host suffix (2026-12-21):
    * [x] replace loose host substring checks with exact or dot-separated domain matching and forge-host prefixes;
    * [x] test true categories plus lookalike hosts such as `notgithub.com` and `tracker.debian.org.evil.example`.

* [x] fix `format_size` scaling for exbibyte values and negative sizes (2026-12-21):
    * [x] report negative sizes as `unknown` and divide through an `EiB` unit before formatting;
    * [x] cover negative, byte, kibibyte, and exbibyte sizes in the text utility test.

* [x] make CLI text truncation and padding UTF-8 aware (2026-12-21):
    * [x] move truncation into `util::truncate_text` with code-point counting and add `util::utf8_length` for padding;
    * [x] test UTF-8 lengths, truncation, whitespace collapse, and edge widths with a new text utility test.

* [x] search `mimeapps.list` files in XDG order (2026-12-21):
    * [x] order config home, config directories, data home applications, and data directory applications, including desktop-specific names;
    * [x] add a path-resolution unit test covering desktop-specific and generic search orders.

* [x] require valid catalog install hints (2026-12-21):
    * [x] reject catalogs with no install hint, an unknown install method, or an empty install value;
    * [x] cover missing, unknown, and empty install hints in the catalog unit test.

* [x] verify member checksums in the ZIP reader's extraction path (2026-12-20):
    * [x] compare the extracted bytes against the entry CRC-32 and reject a mismatch;
    * [x] compute valid checksums in the clue fixtures and test both extraction and corruption rejection.

* [x] route the `catalog enrich` alias and update the CLI usage (2026-12-20):
    * [x] dispatch `catalog enrich` before the generic catalog handler and list `catalog-export` and `catalog-enrich` in usage;
    * [x] test the alias report and the usage output through the command-line test.

* [x] honor the `--` end-of-options marker in CLI parsing (2026-12-20):
    * [x] stop flag and option lookup at `--` and keep dash-prefixed operands in positional parsing;
    * [x] test dash-prefixed and double-dash-prefixed file names through identify and apps.

* [x] preserve `OnlyShowIn` and `NotShowIn` in visible application listings (2026-12-20):
    * [x] retain both desktop-entry fields on discovered applications and pass them to `entry_is_visible`;
    * [x] test GNOME and KDE visibility filtering in the desktop application unit test.

* [x] apply `mimeapps.list` associations when discovering handlers (2026-12-20):
    * [x] honor `Added Associations` and `Removed Associations` in `for_mime`, including canonical and alias default candidates;
    * [x] rank added associations distinctly in the catalog ranking and cover both sections in the desktop application unit test.

* [x] select localized desktop entry names and comments from the active locale (2026-12-20):
    * [x] resolve `LC_ALL`, `LC_MESSAGES`, and `LANG` locale candidates with modifier and language fallbacks;
    * [x] cover exact-country, language, and untranslated fallbacks in the desktop application unit test.

* [x] align the installer's default repository and library path with the project (2026-12-20):
    * [x] use the project repository in the installer URL and default `REPOSITORY`, and report the actual `lib/gnome-filetype-integration` directory;
    * [x] extend the release/install test to check the default release URL and library-path report.

* [x] honor the About probe cache and history (2026-12-20):
    * [x] serve today's recorded result from cache when `b_use_cache` is set and record fresh probes in the About history;
    * [x] leave invalid URLs unrecorded and add unit coverage for cached results and history state.

* [x] reap detached helper processes and close the output pipe on setup failure (2026-12-20):
    * [x] double-fork detached children through a reaped intermediate process so the parent retains no zombie;
    * [x] close the first pipe when creating the second fails and add a process helper unit test.

* [x] bound catalog enrichment concurrency to `--workers` (2026-12-20):
    * [x] replace the unbounded futures with a fixed worker pool sized to `--workers` and the request count;
    * [x] reject non-positive worker counts with a usage error and test concurrency, dry runs, and catalog writes.

* [x] validate ZIP central-directory and member bounds before reading entries (2026-12-20):
    * [x] require every central-directory record and its extra and comment fields to fit inside the declared directory;
    * [x] recheck the file size after reading and reject oversized archives, with unit coverage for malformed records.

* [x] enforce strict JSON parsing and safe number output (2026-12-20):
    * [x] reject malformed numbers, unescaped control characters, and invalid UTF-16 surrogate escapes in the parser;
    * [x] serialize non-finite numbers as `null` and cover both behaviors in the JSON unit test.

* [x] create the C++17 implementation of Desktop filetype Integration (2026-12-20):
    * [x] port the MIME index, clues, identifier, desktop discovery, catalog and ranking, project context, launcher, About history, handler integration, CLI, and GTK4 chooser into `sources/` as C++17 with no Python implementation files;
    * [x] embed the curated application catalog and implement catalog validation, stats, search, show, export, and the Flathub/Debian enrichment commands in C++;
    * [x] add sandboxed shell tests, C++ unit tests, and Xvfb chooser checks under `tests/`;
    * [x] add CMake build rules with `-Wall -Wextra -Wpedantic -Werror`, install/release scripts, site state, and documentation for the C++ project.
