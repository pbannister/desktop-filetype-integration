#!/bin/sh
#
# Test the identifier: magic content, extension hints, agreement, conflict,
# generic containers, and missing files.
#
# Tier: portable (needs the `file` utility; skipped cleanly without it).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool file
skip_unless_tool jq

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

fail() {
    echo "15-file-identifier: $1" >&2
    exit 1
}

check_field() { # <file> <jq expression over f> <expected>
    output=$("$FILETYPE" identify --json "$1") || fail "identify failed for $1"
    actual=$(printf '%s' "$output" | jq -r ".files[0] | $2") \
        || fail "could not evaluate the JSON for $1"
    [ "$actual" = "$3" ] || fail "$1: expected $2 = '$3', got '$actual'"
}

# The C++ unit test exercises the same paths directly.
"$REPOSITORY_ROOT/dataflow.out/build/identifier-test" >/dev/null

check_field "$FIXTURES/sample.png" ".mime" "image/png"
check_field "$FIXTURES/sample.png" ".source" "agreement"
check_field "$FIXTURES/sample.png" ".description" "PNG image"
check_field "$FIXTURES/sample.pdf" ".mime" "application/pdf"
check_field "$FIXTURES/sample.md" ".mime" "text/markdown"
check_field "$FIXTURES/sample.py" ".mime" "text/x-python"
check_field "$FIXTURES/sample-renamed.txt" ".mime" "image/png"
check_field "$FIXTURES/sample-renamed.txt" ".conflict.name_mime" "text/plain"
check_field "$FIXTURES/sample-renamed.txt" ".source" "content"
check_field "$FIXTURES/sample-empty.png" ".mime" "image/png"
check_field "$FIXTURES/sample-empty.png" ".extension.mime" "image/png"
check_field "$FIXTURES/sample-container.docx" ".mime" "application/vnd.openxmlformats-officedocument.wordprocessingml.document"
check_field "$FIXTURES/sample-container.docx" ".magic.mime" "application/zip"
check_field "$FIXTURES/sample.docx" ".mime" "application/vnd.openxmlformats-officedocument.wordprocessingml.document"
check_field "$FIXTURES/sample.tar.gz" ".mime" "application/x-compressed-tar"
check_field "$FIXTURES/sample.tar.gz" ".extension.suffix" "tar.gz"
check_field "$FIXTURES/sample.custom" ".mime" "application/x-custom-format"
check_field "$FIXTURES/sample.custom" ".extension.known" "true"
check_field "$FIXTURES/sample-template.php" ".mime" "application/x-php"
check_field "$FIXTURES/sample-template.php" ".source" "name"
check_field "$FIXTURES/sample-template.php" ".conflict" "null"
check_field "$FIXTURES/sample-code.php" ".mime" "application/x-php"
check_field "$FIXTURES/sample-page.jsp" ".mime" "application/x-jsp"
check_field "$FIXTURES/sample-view.vue" ".mime" "application/x-vue"
check_field "$FIXTURES/sample-template.erb" ".mime" "application/x-erb"
check_field "$FIXTURES/sample-component.jsx" ".mime" "application/x-jsx"
check_field "$FIXTURES/sample-component.tsx" ".mime" "application/x-tsx"
check_field "$FIXTURES/sample-tileset.tsx" ".mime" "application/x-tiled-tsx"
check_field "$FIXTURES/sample-page.shtml" ".mime" "application/x-ssi"
check_field "$FIXTURES/sample.AppImage" ".mime" "application/vnd.appimage"
check_field "$FIXTURES/sample.AppImage" ".category" "package"
check_field "$FIXTURES/sample.AppImage" ".conflict" "null"
check_field "$FIXTURES/sample.gguf" ".mime" "application/x-gguf"
check_field "$FIXTURES/sample.gguf" ".category" "ai"
check_field "$FIXTURES/sample.kml" ".description" "KML geographic data"
check_field "$FIXTURES/sample.kml" ".category" "data"
check_field "$FIXTURES/sample.pkpass" ".category" "wallet"
check_field "$FIXTURES/Dockerfile" ".clues[0].token" "filename:dockerfile"
check_field "$FIXTURES/Makefile" ".clues[0].token" "filename:makefile"
check_field "$FIXTURES/sample-script" ".clues[0].token" "shebang:python"
check_field "$FIXTURES/sample-java-archive" ".clues[0].token" "container:jar"
check_field "$FIXTURES/sample-appimage" ".clues[0].token" "signature:appimage"

# Missing file is a finding, not a crash, and exits nonzero.
set +e
"$FILETYPE" identify --json "$DIRECTORY_TEST/does-not-exist.xyz" > "$DIRECTORY_TEST/missing.json" 2>/dev/null
status=$?
set -e
[ "$status" -eq 1 ] || fail "identify on a missing file exited $status, expected 1"
jq -e '.files[0].exists == false and .files[0].mime == "application/x-missing-file"' \
    "$DIRECTORY_TEST/missing.json" >/dev/null || fail 'the missing-file report is wrong'

# Schema, evidence, and broken symlink.
"$FILETYPE" identify --json "$FIXTURES/sample-renamed.txt" > "$DIRECTORY_TEST/renamed.json"
jq -e '.schema == 1 and .files[0].confidence >= 0 and .files[0].confidence <= 1 and
       .files[0].magic.mime == "image/png" and .files[0].extension.mime == "text/plain" and
       (.files[0].reasons | length) > 0 and .files[0].category == "image"' \
    "$DIRECTORY_TEST/renamed.json" >/dev/null || fail 'the identification document is incomplete'

FILE_BROKEN_LINK="$DIRECTORY_TEST/broken-link.txt"
ln -s "$DIRECTORY_TEST/nonexistent-target.txt" "$FILE_BROKEN_LINK"
"$FILETYPE" identify --json "$FILE_BROKEN_LINK" > "$DIRECTORY_TEST/broken.json"
jq -e '.files[0].mime == "inode/symlink" and .files[0].category == "link" and
       .files[0].is_symlink == true and .files[0].is_regular == false and
       .files[0].is_directory == false and
       ([.files[0].reasons[] | select(test("broken|does not exist"; "i"))] | length) > 0' \
    "$DIRECTORY_TEST/broken.json" >/dev/null || fail 'the broken symlink report is wrong'

echo '15-file-identifier: ok'
exit 0
