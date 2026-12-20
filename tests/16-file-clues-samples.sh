#!/bin/sh
#
# Test the file-type clues against extensionless and renamed samples.
#
# Tier: portable (needs the `file` utility).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool file
skip_unless_tool jq

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

"$REPOSITORY_ROOT/dataflow.out/build/clue-test" >/dev/null

# The C++ unit test exercises collect_clues directly for every container clue
# and shebang edge case.  The end-to-end identifier is checked below.
[ "$("$FILETYPE" identify --json "$FIXTURES/sample-office-extensionless" | jq -r '.files[0].mime')" = 'application/vnd.openxmlformats-officedocument.wordprocessingml.document' ] \
    || { echo '16-file-clues-samples: extensionless office sample not identified' >&2; exit 1; }
[ "$("$FILETYPE" identify --json "$FIXTURES/sample-office-renamed.bin" | jq -r '.files[0].mime')" = 'application/vnd.openxmlformats-officedocument.wordprocessingml.document' ] \
    || { echo '16-file-clues-samples: renamed office sample not identified' >&2; exit 1; }
[ "$("$FILETYPE" identify --json "$FIXTURES/sample-ebook-extensionless" | jq -r '.files[0].mime')" = 'application/epub+zip' ] \
    || { echo '16-file-clues-samples: extensionless ebook sample not identified' >&2; exit 1; }
[ "$("$FILETYPE" identify --json "$FIXTURES/sample-ebook-renamed.dat" | jq -r '.files[0].mime')" = 'application/epub+zip' ] \
    || { echo '16-file-clues-samples: renamed ebook sample not identified' >&2; exit 1; }
[ "$("$FILETYPE" identify --json "$FIXTURES/sample-archive-extensionless" | jq -r '.files[0].mime')" = 'application/zip' ] \
    || { echo '16-file-clues-samples: generic archive changed' >&2; exit 1; }
[ "$("$FILETYPE" identify --json "$FIXTURES/sample-archive-renamed.bin" | jq -r '.files[0].mime')" = 'application/octet-stream' ] \
    || { echo '16-file-clues-samples: renamed generic archive changed' >&2; exit 1; }
[ "$("$FILETYPE" identify --json "$FIXTURES/sample-archive-tar-extensionless" | jq -r '.files[0].mime')" = 'application/gzip' ] \
    || { echo '16-file-clues-samples: extensionless tar changed' >&2; exit 1; }
for name in sample-script sample-script-renamed.bin; do
    token=$("$FILETYPE" identify --json "$FIXTURES/$name" | jq -r '[.files[0].clues[] | select(.token == "shebang:python")] | length')
    [ "$token" -ge 1 ] || { echo "16-file-clues-samples: $name missing shebang clue" >&2; exit 1; }
done
for name in sample-appimage sample-appimage-renamed.bin; do
    out=$("$FILETYPE" identify --json "$FIXTURES/$name")
    [ "$(printf '%s' "$out" | jq -r '.files[0].mime')" = 'application/vnd.appimage' ] \
        || { echo "16-file-clues-samples: $name not AppImage" >&2; exit 1; }
    [ "$(printf '%s' "$out" | jq -r '.files[0].conflict')" = 'null' ] \
        || { echo "16-file-clues-samples: $name reported a conflict" >&2; exit 1; }
done

echo '16-file-clues-samples: ok'
exit 0
