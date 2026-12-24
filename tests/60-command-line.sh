#!/bin/sh
#
# Test the command-line interface end to end against the sandboxed desktop.
#
# Tier: portable (jq and the staged program; the test runner builds it).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool jq
skip_unless_tool file

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

fail() {
    echo "60-command-line: $1" >&2
    exit 1
}

# 1. A JSON identification carries the stable schema and the evidence.
"$FILETYPE" identify --json "$FIXTURES/sample.png" > "$DIRECTORY_TEST/id.json" \
    || fail 'identify --json failed'
jq -e '.schema == 1 and .files[0].mime == "image/png" and
       .files[0].source == "agreement" and
       (.files[0].applications.installed | length) > 0 and
       (.files[0].applications.available | length) > 0 and
       .files[0].applications.default == null' "$DIRECTORY_TEST/id.json" >/dev/null \
    || fail 'the identification document is wrong'

# 1.1 `--` ends option parsing, so dash-prefixed paths are operands.
printf 'hello\n' > "$DIRECTORY_TEST/-dash-sample.txt"
printf 'hello\n' > "$DIRECTORY_TEST/--json"
(cd "$DIRECTORY_TEST" && "$FILETYPE" identify --json -- -dash-sample.txt) \
    > "$DIRECTORY_TEST/dash.json" || fail 'identify -- -dash-sample.txt failed'
jq -e '.files[0].name == "-dash-sample.txt"' "$DIRECTORY_TEST/dash.json" >/dev/null \
    || fail 'the dash-prefixed path was not identified'
(cd "$DIRECTORY_TEST" && "$FILETYPE" identify --json -- --json) \
    > "$DIRECTORY_TEST/dash-json.json" || fail 'identify -- --json failed'
jq -e '.files[0].name == "--json"' "$DIRECTORY_TEST/dash-json.json" >/dev/null \
    || fail 'the double-dash prefixed path was not identified'
(cd "$DIRECTORY_TEST" && "$FILETYPE" apps --json -- --json) \
    > "$DIRECTORY_TEST/dash-apps.json" || fail 'apps -- --json failed'
jq -e '.path == "--json"' "$DIRECTORY_TEST/dash-apps.json" >/dev/null \
    || fail 'the double-dash prefixed path was not used by apps'
printf 'hello\n' > "$DIRECTORY_TEST/--version"
(cd "$DIRECTORY_TEST" && "$FILETYPE" identify --json -- --version) \
    > "$DIRECTORY_TEST/dash-version.json" || fail 'identify -- --version failed'
jq -e '.files[0].name == "--version"' "$DIRECTORY_TEST/dash-version.json" >/dev/null \
    || fail 'the --version operand was not identified'

"$FILETYPE" identify --no-apps "$FIXTURES/sample.png" "$FIXTURES/sample.txt" \
    > "$DIRECTORY_TEST/identify-two.txt" || fail 'identify --no-apps with two files failed'
[ -n "$(tail -n 1 "$DIRECTORY_TEST/identify-two.txt")" ] \
    || fail 'identify left a trailing blank line'
mkdir -p "$DIRECTORY_TEST/exact-mime/mime"
printf '50:text/x-makefile:Makefile\n' > "$DIRECTORY_TEST/exact-mime/mime/globs2"
printf 'all:\n' > "$DIRECTORY_TEST/Makefile"
XDG_DATA_HOME="$DIRECTORY_TEST/exact-mime" "$FILETYPE" identify --apps "$DIRECTORY_TEST/Makefile" \
    > "$DIRECTORY_TEST/makefile-identify.txt" || fail 'identify --apps on Makefile failed'
grep -q '^  Name:       text/x-makefile$' "$DIRECTORY_TEST/makefile-identify.txt" \
    || fail 'extensionless glob match printed a bare dot'

# 2. The global --json flag and the subcommand flag are equivalent.
"$FILETYPE" --json identify "$FIXTURES/sample.txt" > "$DIRECTORY_TEST/global.json" \
    || fail 'global --json failed'
jq -e '.schema == 1 and .files[0].mime == "text/plain"' "$DIRECTORY_TEST/global.json" >/dev/null \
    || fail 'global --json is not the same document'
(cd "$DIRECTORY_TEST" && "$FILETYPE" --json identify -- -dash-sample.txt) \
    > "$DIRECTORY_TEST/global-dash.json" || fail 'global --json with -- failed'
jq -e '.schema == 1 and (.files | length) == 1 and .files[0].name == "-dash-sample.txt"' \
    "$DIRECTORY_TEST/global-dash.json" >/dev/null \
    || fail 'global --json was placed after --'

# 3. The installed and suggested application lists are both reported.
"$FILETYPE" apps --mime application/pdf --json > "$DIRECTORY_TEST/apps.json" \
    || fail 'apps --mime failed'
jq -e '(.applications.installed | map(.name) | index("Test Broken Viewer")) != null and
       .applications.unhandled == true and
       ([.applications.available[] | select(.installed == false)] | length) > 0' \
    "$DIRECTORY_TEST/apps.json" >/dev/null || fail 'the applications document is wrong'
"$FILETYPE" apps --mime application/pdf --installed-only --json \
    > "$DIRECTORY_TEST/apps-installed-only.json" || fail 'apps --installed-only --json failed'
jq -e '.applications.available == [] and (.applications.installed | length) > 0' \
    "$DIRECTORY_TEST/apps-installed-only.json" >/dev/null \
    || fail '--installed-only did not filter the JSON applications document'
"$FILETYPE" apps --mime "TEXT/PLAIN; charset=utf-8" --json \
    > "$DIRECTORY_TEST/apps-normalized.json" || fail 'apps --mime normalization failed'
jq -e '.mime == "text/plain" and (.applications.installed | length) > 0' \
    "$DIRECTORY_TEST/apps-normalized.json" >/dev/null \
    || fail 'the apps --mime value was not normalized'
"$FILETYPE" apps --mime application/pdf > "$DIRECTORY_TEST/apps.txt" \
    || fail 'apps text output failed'
[ "$(tail -c 1 "$DIRECTORY_TEST/apps.txt" | wc -l | tr -d ' ')" -eq 1 ] \
    || fail 'the apps table output did not end with a newline'

# 3.1 The tables mark the default application, and only that one.
for command in apps identify; do
    "$FILETYPE" "$command" "$FIXTURES/sample.txt" > "$DIRECTORY_TEST/default-row.txt" \
        || fail "$command failed for the default row"
    [ "$(grep -c '^default ' "$DIRECTORY_TEST/default-row.txt")" -eq 1 ] \
        || fail "$command did not mark one default application"
    grep -q '^default  *Test Editor ' "$DIRECTORY_TEST/default-row.txt" \
        || fail "$command marked the wrong default application"
done

# 4. A dry run prints the command without starting it.
output=$("$FILETYPE" open --print --app "Test Editor" "$FIXTURES/sample.txt") \
    || fail 'open --print failed'
printf '%s' "$output" | grep -q '/bin/true' || fail 'the printed command is missing the executable'
printf '%s' "$output" | grep -q 'sample.txt' || fail 'the printed command is missing the file'
output=$("$FILETYPE" open --print --app "TEST-EDITOR.DESKTOP" "$FIXTURES/sample.txt") \
    || fail 'open --print with an uppercase desktop ID failed'
printf '%s' "$output" | grep -q '/bin/true' \
    || fail 'the desktop ID did not match the installed application'
mkdir -p "$XDG_DATA_HOME/applications"
cat > "$XDG_DATA_HOME/applications/test-gimp.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=GIMP
Exec=/bin/true %f
MimeType=image/png;
EOF
output=$("$FILETYPE" open --print --app org.gimp.GIMP "$FIXTURES/sample.png") \
    || fail 'open --print with a catalog ID failed'
printf '%s' "$output" | grep -q '/bin/true' \
    || fail 'the catalog ID did not match the installed application'

# 4.1 An Exec line without a file field code still receives the file operand,
#     even when it carries an icon field code.
mkdir -p "$XDG_DATA_HOME/applications"
cat > "$XDG_DATA_HOME/applications/test-icon-only.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Test Icon Only
Icon=test-icon
Exec=/bin/true %i
MimeType=text/plain;
EOF
output=$("$FILETYPE" open --print --app "Test Icon Only" "$FIXTURES/sample.txt") \
    || fail 'open --print with a %i-only Exec failed'
printf '%s' "$output" | grep -q 'sample.txt' \
    || fail 'an Exec without a file field code did not receive the file'

# 5. Without --app, the working default is used.
output=$("$FILETYPE" open --print "$FIXTURES/sample.txt") || fail 'open --print with the default failed'
printf '%s' "$output" | grep -q 'sample.txt' || fail 'the default command is missing the file'

# 5.1 The default dry run uses gio when available and never launches.
output=$(env FILETYPE_INTEGRATION_NO_GIO=0 "$FILETYPE" open --default --print "$FIXTURES/sample.txt" 2>&1) \
    || fail 'open --default --print failed'
printf '%s' "$output" | grep -q 'Dry run' || fail 'the dry-run message is absent'
printf '%s' "$output" | grep -q 'gio open' || fail 'the dry-run command is absent'
DIRECTORY_FALLBACK_BIN="$DIRECTORY_TEST/fallbackbin"
mkdir -p "$DIRECTORY_FALLBACK_BIN"
printf '#!/nonexistent\n' > "$DIRECTORY_FALLBACK_BIN/gio"
printf '#!/bin/sh\nexit 0\n' > "$DIRECTORY_FALLBACK_BIN/xdg-open"
chmod 755 "$DIRECTORY_FALLBACK_BIN/gio" "$DIRECTORY_FALLBACK_BIN/xdg-open"
output=$(PATH="$DIRECTORY_FALLBACK_BIN:$PATH" FILETYPE_INTEGRATION_NO_GIO=0 \
    "$FILETYPE" open --default "$FIXTURES/sample.txt" 2>&1) \
    || fail 'open --default did not fall back to xdg-open'
printf '%s' "$output" | grep -q 'Started xdg-open' \
    || fail 'the xdg-open fallback was not used'
mkdir -p "$DIRECTORY_TEST/relative/sub"
printf 'hello\n' > "$DIRECTORY_TEST/relative/sub/file.txt"
output=$(cd "$DIRECTORY_TEST/relative" && \
    env FILETYPE_INTEGRATION_NO_GIO=0 "$FILETYPE" open --default --print \
        "./sub/../sub/file.txt" 2>&1) \
    || fail 'open --default --print with a relative path failed'
printf '%s' "$output" | grep -q '/relative/sub/file.txt' \
    || fail 'the file URI did not resolve the relative path'
if printf '%s' "$output" | grep -q '/\./'; then
    fail 'the file URI was not normalized'
fi
# 5.2 The xdg-open dry run also resolves a relative path to an absolute one.
output=$(cd "$DIRECTORY_TEST/relative" && \
    PATH="$DIRECTORY_FALLBACK_BIN:$PATH" FILETYPE_INTEGRATION_NO_GIO=1 \
    "$FILETYPE" open --default --print "./sub/../sub/file.txt" 2>&1) \
    || fail 'open --default --print with a relative path and no gio failed'
printf '%s' "$output" | grep -q 'xdg-open' \
    || fail 'the xdg-open dry-run command is absent'
printf '%s' "$output" | grep -q "/relative/sub/file.txt" \
    || fail 'the xdg-open command did not resolve the relative path'
if printf '%s' "$output" | grep -q -- './sub/../sub/file.txt'; then
    fail 'the xdg-open command kept the relative path'
fi

# 5.3 An application receives an absolute path, so a name that starts with a
#     dash cannot be read as an option.
printf 'hello\n' > "$DIRECTORY_TEST/relative/-dash.txt"
output=$(cd "$DIRECTORY_TEST/relative" && \
    "$FILETYPE" open --print --app "Test Editor" -- -dash.txt) \
    || fail 'open --print with a dash-prefixed file failed'
printf '%s' "$output" | grep -q '^/bin/true /.*/relative/-dash.txt$' \
    || fail 'the application command did not receive an absolute path'

# 6. A catalog application that is not installed is refused with its command.
set +e
"$FILETYPE" open --print --app Inkscape "$FIXTURES/sample.png" > "$DIRECTORY_TEST/missing-app.out" 2>&1
status=$?
set -e
[ "$status" -eq 3 ] || fail "open for a missing application exited $status, expected 3"
grep -q 'not installed' "$DIRECTORY_TEST/missing-app.out" || fail 'the missing-application message is absent'
grep -q 'inkscape' "$DIRECTORY_TEST/missing-app.out" || fail 'the install hint is absent'

# 6.1 An installed command-line tool with no desktop entry is reported as
#     such, and is not offered its own install commands.
DIRECTORY_FAKEBIN="$DIRECTORY_TEST/fakebin"
mkdir -p "$DIRECTORY_FAKEBIN"
printf '#!/bin/sh\nexit 0\n' > "$DIRECTORY_FAKEBIN/vim"
chmod 755 "$DIRECTORY_FAKEBIN/vim"
set +e
PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" open --app Vim "$FIXTURES/sample.txt" \
    > "$DIRECTORY_TEST/cli-tool.out" 2>&1
status=$?
set -e
[ "$status" -eq 1 ] || fail "open for a command-line tool exited $status, expected 1"
grep -q 'no desktop entry to launch' "$DIRECTORY_TEST/cli-tool.out" \
    || fail 'the command-line-tool message is absent'
if grep -q 'apt install' "$DIRECTORY_TEST/cli-tool.out"; then
    fail 'an installed tool was told to install itself'
fi

# 7. Scanning reports files that need help, and can fail for a script.
"$FILETYPE" scan --json "$FIXTURES" > "$DIRECTORY_TEST/scan.json" || fail 'scan --json failed'
jq -e '.schema == 1 and .summary.files >= 8 and .summary.unhandled >= 1 and
       any(.files[]; .path | endswith("sample.custom"))' \
    "$DIRECTORY_TEST/scan.json" >/dev/null || fail 'the scan document is wrong'
set +e
"$FILETYPE" scan --unhandled-only --fail-on-unhandled "$FIXTURES" >/dev/null 2>&1
status=$?
set -e
[ "$status" -eq 4 ] || fail "scan --fail-on-unhandled exited $status, expected 4"

# 7.1 The scan limit bounds a single directory.
DIRECTORY_LIMIT="$DIRECTORY_TEST/limit"
mkdir -p "$DIRECTORY_LIMIT"
number_limit=0
while [ "$number_limit" -lt 12 ]; do
    : > "$DIRECTORY_LIMIT/file-$number_limit.bin"
    number_limit=$((number_limit + 1))
done
"$FILETYPE" scan --limit 3 --json "$DIRECTORY_LIMIT" > "$DIRECTORY_TEST/limit.json" \
    || fail 'scan --limit failed'
jq -e '.summary.files == 3 and (.files | length) == 3' "$DIRECTORY_TEST/limit.json" >/dev/null \
    || fail 'the scan limit was not enforced'

# 7.1.0 A long scan reports progress on standard error every 100 files.
DIRECTORY_PROGRESS="$DIRECTORY_TEST/progress"
mkdir -p "$DIRECTORY_PROGRESS"
number_progress=0
while [ "$number_progress" -lt 150 ]; do
    : > "$DIRECTORY_PROGRESS/file-$number_progress.bin"
    number_progress=$((number_progress + 1))
done
"$FILETYPE" scan --json "$DIRECTORY_PROGRESS" > "$DIRECTORY_TEST/progress.json" \
    2> "$DIRECTORY_TEST/progress.txt" || fail 'scan with progress reporting failed'
[ "$(grep -c '^filetype scan: checked [0-9]* files$' "$DIRECTORY_TEST/progress.txt")" -eq 1 ] \
    || fail 'scan did not report progress once per 100 files'
grep -q '^filetype scan: checked 100 files$' "$DIRECTORY_TEST/progress.txt" \
    || fail 'scan progress did not report 100 files'
jq -e '.summary.files == 150' "$DIRECTORY_TEST/progress.json" >/dev/null \
    || fail 'the progress scan did not count every file'

# 7.1.0.1 A trailing slash on a scan directory does not double in the paths.
DIRECTORY_SLASH="$DIRECTORY_TEST/slash"
mkdir -p "$DIRECTORY_SLASH/sub"
printf 'text\n' > "$DIRECTORY_SLASH/sub/a.txt"
"$FILETYPE" scan --json "$DIRECTORY_SLASH//" > "$DIRECTORY_TEST/slash.json" \
    || fail 'scan with trailing slashes failed'
jq -e --arg path "$DIRECTORY_SLASH/sub/a.txt" '[.files[].path] == [$path]' \
    "$DIRECTORY_TEST/slash.json" >/dev/null || fail 'a scan path has a double slash'

# 7.1.1 A non-regular scan root is counted as skipped.
if command -v mkfifo >/dev/null 2>&1; then
    mkfifo "$DIRECTORY_TEST/scan-fifo"
    "$FILETYPE" scan --json "$DIRECTORY_TEST/scan-fifo" \
        > "$DIRECTORY_TEST/scan-fifo.json" || fail 'scan on a FIFO root failed'
    jq -e '.summary.files == 0 and .summary.skipped == 1 and .summary.errors == 0' \
        "$DIRECTORY_TEST/scan-fifo.json" >/dev/null \
        || fail 'a non-regular scan root was not counted as skipped'
fi

# 7.1.2 An unreadable scan directory is counted as an error.
if [ "$(id -u)" -ne 0 ]; then
    DIRECTORY_DENIED="$DIRECTORY_TEST/denied-scan"
    mkdir -p "$DIRECTORY_DENIED"
    : > "$DIRECTORY_DENIED/file.txt"
    chmod 000 "$DIRECTORY_DENIED"
    set +e
    "$FILETYPE" scan --json "$DIRECTORY_DENIED" \
        > "$DIRECTORY_TEST/denied-scan.json" 2>/dev/null
    status=$?
    set -e
    chmod 755 "$DIRECTORY_DENIED"
    [ "$status" -eq 1 ] || fail "scan on an unreadable directory exited $status, expected 1"
    jq -e '.summary.files == 0 and .summary.errors == 1' \
        "$DIRECTORY_TEST/denied-scan.json" >/dev/null \
        || fail 'an unreadable scan directory was not counted as an error'
fi

# 7.1.2.1 apps and open name a permission denial instead of a missing file.
if [ "$(id -u)" -ne 0 ]; then
    chmod 000 "$DIRECTORY_DENIED"
    for command in apps open; do
        set +e
        output=$("$FILETYPE" "$command" "$DIRECTORY_DENIED/file.txt" 2>&1)
        status=$?
        set -e
        [ "$status" -eq 1 ] || fail "$command on an inaccessible file exited $status, expected 1"
        [ "$output" = "filetype $command: permission denied: $DIRECTORY_DENIED/file.txt" ] \
            || fail "$command did not report the permission denial: $output"
    done
    chmod 755 "$DIRECTORY_DENIED"
fi

# 7.1.3 A scan root that cannot be traversed reports the permission denial.
if [ "$(id -u)" -ne 0 ]; then
    DIRECTORY_HIDDEN="$DIRECTORY_TEST/hidden-parent"
    mkdir -p "$DIRECTORY_HIDDEN/inner"
    chmod 000 "$DIRECTORY_HIDDEN"
    set +e
    output=$("$FILETYPE" scan "$DIRECTORY_HIDDEN/inner" 2>&1)
    status=$?
    set -e
    chmod 755 "$DIRECTORY_HIDDEN"
    [ "$status" -eq 1 ] || fail "scan on an untraversable root exited $status, expected 1"
    printf '%s' "$output" | grep -q 'permission denied' \
        || fail 'scan did not report the permission denial'
fi

# 7.2 Scanning calls `file` once per file (no prose description probe).
DIRECTORY_COUNTBIN="$DIRECTORY_TEST/countbin"
FILE_COUNT="$DIRECTORY_TEST/file-calls.log"
REAL_FILE=$(command -v file)
mkdir -p "$DIRECTORY_COUNTBIN"
cat > "$DIRECTORY_COUNTBIN/file" <<EOF
#!/bin/sh
echo call >> "$FILE_COUNT"
exec "$REAL_FILE" "\$@"
EOF
chmod 755 "$DIRECTORY_COUNTBIN/file"
: > "$FILE_COUNT"
PATH="$DIRECTORY_COUNTBIN:$PATH" "$FILETYPE" scan --limit 3 --json "$DIRECTORY_LIMIT" \
    > "$DIRECTORY_TEST/count.json" || fail 'scan with counting file wrapper failed'
file_calls=$(wc -l < "$FILE_COUNT" | tr -d ' ')
[ "$file_calls" -eq 3 ] || fail "scan invoked file $file_calls times for 3 files, expected 3"

# 8. Type inspection works for a compound extension and a MIME type.
"$FILETYPE" types --ext tar.gz | grep -q 'application/x-compressed-tar' \
    || fail 'types --ext did not resolve tar.gz'
"$FILETYPE" types --mime text/markdown | grep -q 'Markdown document' \
    || fail 'types --mime did not describe markdown'

# 9. Catalog commands work and validate the shipped data.
"$FILETYPE" apps --actions --mime application/pdf --json > "$DIRECTORY_TEST/actions.json" \
    || fail 'listing PDF actions failed'
jq -e '(.actions | length) == 15 and
    ([.actions[].tools[].id] | unique | length) == 17 and
    any(.actions[]; .action == "extract-images" and [.tools[].id] == ["poppler-utils"]) and
    any(.actions[]; .action == "render-pages" and ([.tools[].id] | sort) == ["ghostscript","poppler-utils"])' \
    "$DIRECTORY_TEST/actions.json" >/dev/null || fail 'the PDF actions mixed up images and pages'
"$FILETYPE" apps --action annotate "$FIXTURES/sample.pdf" --json > "$DIRECTORY_TEST/annotate.json" \
    || fail 'annotation lookup failed'
jq -e '(.actions | length) == 1 and .actions[0].action == "annotate" and
    any(.actions[0].tools[]; .id == "org.kde.okular" and .support == "native") and
    any(.actions[0].tools[]; .id == "com.github.xournalpp.xournalpp" and .support == "import" and
        .evidence == "curated" and (.detail | contains("Export")))' \
    "$DIRECTORY_TEST/annotate.json" >/dev/null || fail 'annotation comparison is wrong'
"$FILETYPE" apps --action=recognize-text --mime application/pdf | grep -q OCRmyPDF \
    || fail 'the OCR action did not name OCRmyPDF'
"$FILETYPE" apps --actions --mime text/plain --json | jq -e '.actions == []' >/dev/null \
    || fail 'PDF capabilities leaked into another format'
cat > "$XDG_DATA_HOME/applications/com.github.xournalpp.xournalpp.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Xournal++
Exec=/bin/true %f
MimeType=application/pdf;
EOF
"$FILETYPE" apps --action annotate --installed-only --mime application/pdf --json \
    | jq -e '[.actions[].tools[] | select(.installed) | .id] == ["com.github.xournalpp.xournalpp"]
        and (.actions[0].tools | length) == 1' >/dev/null || fail 'installed-only lost the annotator'
rm "$XDG_DATA_HOME/applications/com.github.xournalpp.xournalpp.desktop"
"$FILETYPE" catalog validate | grep -q 'Catalog valid' || fail 'catalog validate failed'
"$FILETYPE" catalog search gimp --json > "$DIRECTORY_TEST/search.json" || fail 'catalog search failed'
jq -e 'any(.applications[]; .id == "org.gimp.GIMP")' "$DIRECTORY_TEST/search.json" >/dev/null \
    || fail 'the catalog search document is wrong'
"$FILETYPE" catalog search --json 'Raster image editor' > "$DIRECTORY_TEST/phrase.json" \
    || fail 'catalog search rejected a quoted phrase'
jq -e '.query == "Raster image editor" and any(.applications[]; .id == "org.gimp.GIMP")' \
    "$DIRECTORY_TEST/phrase.json" >/dev/null || fail 'catalog search lost the quoted phrase'
"$FILETYPE" catalog show org.gimp.GIMP | grep -q 'Raster image editor' \
    || fail 'catalog show did not print the purpose'

# 9.1 The catalog enrich alias and usage list the catalog helper commands.
cat > "$DIRECTORY_TEST/empty-catalog.json" <<'JSON'
{"schema": 1, "applications": []}
JSON
"$FILETYPE" catalog enrich --catalog "$DIRECTORY_TEST/empty-catalog.json" --dry-run --json \
    > "$DIRECTORY_TEST/enrich-alias.json" || fail 'catalog enrich alias failed'
jq -e '.candidates == 0 and .found == 0 and .dry_run == true' \
    "$DIRECTORY_TEST/enrich-alias.json" >/dev/null \
    || fail 'the catalog enrich alias report is wrong'
"$FILETYPE" catalog --json enrich --catalog "$DIRECTORY_TEST/empty-catalog.json" --dry-run \
    > "$DIRECTORY_TEST/enrich-alias-option.json" \
    || fail 'catalog --json enrich alias failed'
jq -e '.candidates == 0 and .found == 0 and .dry_run == true' \
    "$DIRECTORY_TEST/enrich-alias-option.json" >/dev/null \
    || fail 'the catalog enrich alias with a leading option is wrong'
"$FILETYPE" catalog --source debian enrich --catalog "$DIRECTORY_TEST/empty-catalog.json" \
    --dry-run --json > "$DIRECTORY_TEST/enrich-alias-value-option.json" \
    || fail 'catalog --source debian enrich alias failed'
jq -e '.candidates == 0 and .found == 0 and .dry_run == true' \
    "$DIRECTORY_TEST/enrich-alias-value-option.json" >/dev/null \
    || fail 'the catalog enrich alias with a leading value option is wrong'
set +e
usage_output=$("$FILETYPE" 2>&1)
usage_status=$?
set -e
[ "$usage_status" -eq 2 ] || fail "usage exited $usage_status, expected 2"
printf '%s\n' "$usage_output" | grep -q 'Run filetype --help' \
    || fail 'usage does not point to --help'
"$FILETYPE" --help | grep -q '^  catalog-enrich ' \
    || fail 'help omits catalog-enrich'
"$FILETYPE" --help | grep -q '^  catalog-export ' \
    || fail 'help omits catalog-export'

# 9.2 The About history is inspectable and clearable.
"$FILETYPE" about-history --json > "$DIRECTORY_TEST/about-history.json" \
    || fail 'about-history --json failed'
jq -e '.schema == 1 and (.history | type) == "array" and (.path | endswith("about-sites.json"))' \
    "$DIRECTORY_TEST/about-history.json" >/dev/null || fail 'the About history document is wrong'
"$FILETYPE" about-history --clear --json > "$DIRECTORY_TEST/about-clear.json" \
    || fail 'about-history --clear failed'
jq -e '.cleared == true and .history == []' "$DIRECTORY_TEST/about-clear.json" >/dev/null \
    || fail 'the cleared About history document is wrong'
printf 'not a directory\n' > "$DIRECTORY_TEST/cache-file"
set +e
XDG_CACHE_HOME="$DIRECTORY_TEST/cache-file" "$FILETYPE" about-history --clear \
    > "$DIRECTORY_TEST/about-clear-fail.out" 2>&1
status=$?
set -e
[ "$status" -eq 1 ] || fail "about-history --clear failure exited $status, expected 1"
grep -q 'cannot write' "$DIRECTORY_TEST/about-clear-fail.out" \
    || fail 'the About history write failure was not reported'

# 10. Doctor reports machine checks without failing on warnings.
"$FILETYPE" doctor --json > "$DIRECTORY_TEST/doctor.json" || fail 'doctor failed'
jq -e '.checks | length > 0' "$DIRECTORY_TEST/doctor.json" >/dev/null || fail 'doctor has no checks'
jq -e 'any(.checks[]; .check == "MIME database")' "$DIRECTORY_TEST/doctor.json" >/dev/null \
    || fail 'doctor has no MIME database check'
jq -e '[.checks[] | select(.status == "FAIL")] | length == 0' "$DIRECTORY_TEST/doctor.json" >/dev/null \
    || fail 'doctor reported a failure'

# 11. Missing files are findings, not crashes.
set +e
"$FILETYPE" identify "$DIRECTORY_TEST/missing.xyz" >/dev/null 2>&1
status=$?
set -e
[ "$status" -eq 1 ] || fail "identify on a missing file exited $status, expected 1"
set +e
"$FILETYPE" identify - --json > "$DIRECTORY_TEST/single-dash.json" 2>/dev/null
status=$?
set -e
[ "$status" -eq 1 ] || fail "identify - exited $status, expected 1"
jq -e '.files[0].name == "-" and .files[0].exists == false' "$DIRECTORY_TEST/single-dash.json" \
    >/dev/null || fail 'single-dash - was not treated as a file operand'

# 12. Handler status is honest about a handler that is not installed.
set +e
"$FILETYPE" handler status --json > "$DIRECTORY_TEST/handler.json" 2>/dev/null
status=$?
set -e
[ "$status" -eq 3 ] || fail "handler status exited $status, expected 3"
jq -e '.handler.installed == false' "$DIRECTORY_TEST/handler.json" >/dev/null \
    || fail 'the handler status document is wrong'

# 13. Version is a build fact, not an empty string.
"$FILETYPE" version | grep -q '^filetype ' || fail 'version is missing the program name'
"$FILETYPE" --version | grep -q '^filetype ' || fail '--version is missing the program name'
"$FILETYPE" version --json > "$DIRECTORY_TEST/version.json" || fail 'version --json failed'
jq -e '.schema == 1 and .program == "filetype" and (.version | length) > 0 and
       (.build_counter | type) == "number" and (.line | startswith("filetype "))' \
    "$DIRECTORY_TEST/version.json" >/dev/null || fail 'the version JSON document is wrong'
"$FILETYPE" --json version > "$DIRECTORY_TEST/global-version.json" \
    || fail '--json version failed'
jq -e '.schema == 1 and .program == "filetype"' "$DIRECTORY_TEST/global-version.json" >/dev/null \
    || fail 'the global --json version document is wrong'

# 14. Negative --limit values are usage errors (exit 2).
set +e
"$FILETYPE" types --limit -1 >/dev/null 2>&1
status=$?
set -e
[ "$status" -eq 2 ] || fail "types --limit -1 exited $status, expected 2"
set +e
"$FILETYPE" about-history --limit -1 >/dev/null 2>&1
status=$?
set -e
[ "$status" -eq 2 ] || fail "about-history --limit -1 exited $status, expected 2"

# 15. Missing or empty option values are usage errors (exit 2).
expect_usage() {
    set +e
    "$@" >/dev/null 2>&1
    status=$?
    set -e
    [ "$status" -eq 2 ] || fail "$* exited $status, expected 2"
}
"$FILETYPE" --help > "$DIRECTORY_TEST/help-top.txt" || fail 'filetype --help failed'
for command_name in identify apps open choose handle scan handler catalog about-history \
    types doctor version catalog-export catalog-enrich; do
    grep -q "^  $command_name " "$DIRECTORY_TEST/help-top.txt" \
        || fail "filetype --help does not list $command_name on its own line"
done
set +e
"$FILETYPE" >/dev/null 2> "$DIRECTORY_TEST/no-args.txt"
status_no_args=$?
set -e
[ "$status_no_args" -eq 2 ] || fail "filetype with no arguments exited $status_no_args, expected 2"
grep -q 'Run filetype --help' "$DIRECTORY_TEST/no-args.txt" \
    || fail 'the no-argument usage error does not point to --help'

expect_usage_fix() {
    expected_fix=$1
    shift
    set +e
    "$@" >/dev/null 2> "$DIRECTORY_TEST/usage-fix.txt"
    status=$?
    set -e
    [ "$status" -eq 2 ] || fail "$* exited $status, expected 2"
    grep -q -- "$expected_fix" "$DIRECTORY_TEST/usage-fix.txt" \
        || fail "$* did not name the fix: $expected_fix"
}
"$FILETYPE" identify --apps "$FIXTURES/sample.png" > "$DIRECTORY_TEST/role-output.txt" \
    || fail 'identify --apps sample.png failed'
grep -q 'Role' "$DIRECTORY_TEST/role-output.txt" \
    || fail 'identify output has no Role column'
grep -q 'Usefulness' "$DIRECTORY_TEST/role-output.txt" \
    || fail 'identify output has no Usefulness column'
grep -q 'Why:' "$DIRECTORY_TEST/role-output.txt" \
    || fail 'identify output has no Why line for a ranked application'
"$FILETYPE" apps "$FIXTURES/sample.png" > "$DIRECTORY_TEST/apps-role-output.txt" \
    || fail 'apps sample.png failed'
grep -q 'Viewer' "$DIRECTORY_TEST/apps-role-output.txt" \
    || fail 'apps output has no role label'
grep -q 'Why:' "$DIRECTORY_TEST/apps-role-output.txt" \
    || fail 'apps output has no Why line for a ranked application'
expect_usage "$FILETYPE" apps --intent sideways "$FIXTURES/sample.png"
expect_usage "$FILETYPE" identify --intent sideways "$FIXTURES/sample.png"
"$FILETYPE" identify --apps --json --intent view "$FIXTURES/sample.png" \
    > "$DIRECTORY_TEST/intent-view.json" || fail 'identify --intent view failed'
jq -e '.files[0].applications.available[0].roles | index("view")' \
    "$DIRECTORY_TEST/intent-view.json" >/dev/null \
    || fail 'a view intent did not rank a viewer first among available applications'
"$FILETYPE" identify --apps --json --intent run "$FIXTURES/sample-shell-script" \
    > "$DIRECTORY_TEST/intent-run.json" || fail 'identify --intent run failed'
jq -e '.files[0].applications.available[0].roles | index("run")' \
    "$DIRECTORY_TEST/intent-run.json" >/dev/null \
    || fail 'a run intent did not rank a runner first among available applications'
expect_usage_fix 'Pass a file path' "$FILETYPE" identify
expect_usage_fix 'filetype choose notes.txt' "$FILETYPE" choose
expect_usage_fix 'filetype handle notes.txt' "$FILETYPE" handle
expect_usage_fix 'filetype catalog search' "$FILETYPE" catalog search
expect_usage_fix 'filetype catalog show' "$FILETYPE" catalog show
expect_usage_fix 'Pass a file path' "$FILETYPE" open
expect_usage_fix 'Pass --mime text/plain' "$FILETYPE" apps --mime
expect_usage_fix 'Pass --depth' "$FILETYPE" scan --depth x "$FIXTURES"
expect_usage_fix 'Pass --limit 0' "$FILETYPE" scan --limit -5 "$FIXTURES"
expect_usage_fix 'Pass --ext txt' "$FILETYPE" types txt
expect_usage "$FILETYPE" types --mime=text/plain extra
expect_usage "$FILETYPE" types --limit 1 -- --json
expect_usage "$FILETYPE" types -
expect_usage_fix 'Quote' "$FILETYPE" catalog search Raster image editor
expect_usage "$FILETYPE" catalog show org.gimp.GIMP --json extra
expect_usage "$FILETYPE" catalog stats extra
expect_usage "$FILETYPE" catalog validate -- other.json
expect_usage_fix 'Pass --catalog' "$FILETYPE" catalog-enrich --dry-run \
    --catalog "$DIRECTORY_TEST/empty-catalog.json" other.json
expect_usage "$FILETYPE" catalog --source debian enrich --dry-run \
    --catalog="$DIRECTORY_TEST/empty-catalog.json" -- extra
expect_usage "$FILETYPE" apps --mime --json
expect_usage "$FILETYPE" apps --action missing --mime application/pdf
expect_usage "$FILETYPE" apps --action= --mime application/pdf
expect_usage "$FILETYPE" apps --actions --intent edit --mime application/pdf
expect_usage "$FILETYPE" apps --action read --actions --mime application/pdf
expect_usage "$FILETYPE" apps --mime= --json
expect_usage "$FILETYPE" apps --mime not-a-mime --json
expect_usage "$FILETYPE" apps --mime application/pdf "$FIXTURES/sample.txt"
expect_usage "$FILETYPE" apps --mime=application/pdf "$FIXTURES/sample.txt"
expect_usage "$FILETYPE" apps "$FIXTURES/sample.txt" --mime application/pdf
expect_usage "$FILETYPE" types --mime not-a-mime
expect_usage "$FILETYPE" open --app --print "$FIXTURES/sample.txt"
expect_usage "$FILETYPE" open --app= --print "$FIXTURES/sample.txt"
expect_usage "$FILETYPE" types --mime
expect_usage "$FILETYPE" types --mime --json
expect_usage "$FILETYPE" types --ext
expect_usage "$FILETYPE" types --ext=
expect_usage "$FILETYPE" types --mime text/plain --ext txt
expect_usage "$FILETYPE" identify --apps --no-apps "$FIXTURES/sample.txt"
expect_usage "$FILETYPE" open --default --app "Test Editor" --print "$FIXTURES/sample.txt"
expect_usage "$FILETYPE" open --print --app NoSuchApp "$FIXTURES/sample.custom"
expect_usage "$FILETYPE" scan --depth -2 "$FIXTURES"
expect_usage "$FILETYPE" scan --depth 999999999999 "$FIXTURES"
"$FILETYPE" scan --depth -1 --limit 1 "$FIXTURES" >/dev/null \
    || fail 'scan --depth -1 failed'

# 16. An unknown option is a usage error for every subcommand, never ignored.
expect_unknown_option() {
    option_unknown=$1
    shift
    set +e
    "$FILETYPE" "$@" > "$DIRECTORY_TEST/unknown-option.out" 2>&1
    status=$?
    set -e
    [ "$status" -eq 2 ] || fail "filetype $* exited $status, expected 2"
    grep -q -- "unknown option $option_unknown\$" "$DIRECTORY_TEST/unknown-option.out" \
        || fail "filetype $* did not name the unknown option"
}
expect_unknown_option --jsn --jsn identify "$FIXTURES/sample.txt"
expect_unknown_option --jsn identify --jsn "$FIXTURES/sample.txt"
expect_unknown_option -j identify -j "$FIXTURES/sample.txt"
expect_unknown_option --installed apps --installed "$FIXTURES/sample.txt"
expect_unknown_option --prnt open --prnt "$FIXTURES/sample.txt"
expect_unknown_option --self choose --self "$FIXTURES/sample.txt"
expect_unknown_option --self handle --self "$FIXTURES/sample.txt"
expect_unknown_option --limt scan --limt 1 "$FIXTURES"
expect_unknown_option --limt=1 scan --limt=1 "$FIXTURES"
expect_unknown_option --jsn catalog stats --jsn
expect_unknown_option --dry catalog enrich --dry
expect_unknown_option --dry catalog-enrich --dry
expect_unknown_option --fail catalog-export --fail
expect_unknown_option --clr about-history --clr
expect_unknown_option --extn types --extn txt
expect_unknown_option --jsn doctor --jsn
expect_unknown_option --jsn version --jsn
find "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" -type f | sort > "$DIRECTORY_TEST/unknown-before.txt"
expect_unknown_option --dry-rnu handler install --dry-rnu
expect_unknown_option --dry-run=yes handler install --dry-run=yes
expect_unknown_option -n handler install -n
expect_usage_fix 'Pass one action' "$FILETYPE" handler install -- --dry-run
expect_usage "$FILETYPE" handler install uninstall
expect_usage "$FILETYPE" handler uninstall extra
expect_usage "$FILETYPE" handler status extra
expect_usage "$FILETYPE" handler '' install
expect_usage "$FILETYPE" apps "$FIXTURES/sample.txt" "$FIXTURES/sample.custom"
expect_usage "$FILETYPE" apps --mime text/plain "$FIXTURES/sample.txt" extra
expect_usage "$FILETYPE" open "$FIXTURES/sample.txt" "$FIXTURES/sample.custom"
expect_usage "$FILETYPE" open --print "$FIXTURES/sample.txt" -- "$FIXTURES/sample.custom"
expect_usage "$FILETYPE" choose "$FIXTURES/sample.txt" "$FIXTURES/sample.custom"
expect_usage "$FILETYPE" choose -- "$FIXTURES/sample.txt" "$FIXTURES/sample.custom"
expect_usage "$FILETYPE" handle "$FIXTURES/sample.txt" "$FIXTURES/sample.custom"
expect_usage "$FILETYPE" doctor extra
expect_usage "$FILETYPE" doctor -- extra
expect_usage "$FILETYPE" version extra
expect_usage "$FILETYPE" version --json extra
expect_usage "$FILETYPE" catalog-export extra
expect_usage "$FILETYPE" catalog-export -- extra
find "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" -type f | sort > "$DIRECTORY_TEST/unknown-after.txt"
cmp -s "$DIRECTORY_TEST/unknown-before.txt" "$DIRECTORY_TEST/unknown-after.txt" \
    || fail 'a mistyped dry run installed the handler'

# 17. --help and -h print the usage and run nothing.
for option_help in --help -h; do
    "$FILETYPE" "$option_help" > "$DIRECTORY_TEST/help.out" || fail "$option_help failed"
    grep -q '^usage: filetype' "$DIRECTORY_TEST/help.out" || fail "$option_help printed no usage"
    "$FILETYPE" handler install "$option_help" > "$DIRECTORY_TEST/help.out" \
        || fail "handler install $option_help failed"
    grep -q '^usage: filetype' "$DIRECTORY_TEST/help.out" \
        || fail "handler install $option_help printed no usage"
done
[ ! -e "$XDG_DATA_HOME/applications/filetype-handler.desktop" ] \
    || fail 'handler install --help installed the handler'
set +e
"$FILETYPE" identify -- --help > "$DIRECTORY_TEST/help.out" 2>&1
status=$?
set -e
[ "$status" -eq 1 ] || fail "identify -- --help exited $status, expected 1"

echo '60-command-line: ok'
exit 0
