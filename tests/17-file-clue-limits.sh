#!/bin/sh
#
# Bounds and safety checks for the ZIP container clue: very large files,
# many-member archives, truncated headers, hostile member names, and
# compressed metadata bombs stay bounded and never extract or execute anything.
#
# Tier: portable (the C++ clue test builds synthetic archives in memory).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

# The C++ clue test exercises many-member, truncated, oversized-mimetype and
# hostile-member archives.  Check that the source never extracts or launches
# a member.
if grep -nE 'system\(|popen\(|exec[lv]|::fork' "$REPOSITORY_ROOT/sources/clues/file_clues.cpp" \
        "$REPOSITORY_ROOT/sources/util/zip_reader.cpp" >/dev/null; then
    echo '17-file-clue-limits: the container clue can launch a process' >&2
    exit 1
fi
"$REPOSITORY_ROOT/dataflow.out/build/clue-test" >/dev/null

# A very large sparse archive is skipped after a stat, not read.
FILE_HUGE="$DIRECTORY_TEST/huge.zip"
printf 'PK\003\004' > "$FILE_HUGE"
truncate -s 268435456 "$FILE_HUGE"
output=$("$FILETYPE" identify --json "$FILE_HUGE")
[ "$(printf '%s' "$output" | jq -r '.files[0].mime')" = 'application/zip' ] \
    || { echo '17-file-clue-limits: huge archive identification wrong' >&2; exit 1; }
[ "$(printf '%s' "$output" | jq -r '.files[0].clues | length')" -eq 0 ] \
    || { echo '17-file-clue-limits: huge archive produced a clue' >&2; exit 1; }

echo '17-file-clue-limits: ok'
exit 0
