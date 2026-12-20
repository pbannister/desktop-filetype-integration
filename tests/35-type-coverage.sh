#!/bin/sh
#
# Prove that every known file type gets at least one candidate application.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool jq

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

# application-catalog-test checks every type in the fixture MIME database.
"$REPOSITORY_ROOT/dataflow.out/build/application-catalog-test" >/dev/null

# Also walk the command-line path over every known fixture type.
count=0
for mime in $("$FILETYPE" types --json | jq -r '.types[].mime' | sort -u); do
    case "$mime" in inode/*) continue ;; esac
    count=$((count + 1))
    n=$("$FILETYPE" apps --mime "$mime" --json |
        jq '[(.applications.installed[]), (.applications.available[])] | length')
    [ "$n" -ge 1 ] || { echo "35-type-coverage: $mime has no candidate" >&2; exit 1; }
done
[ "$count" -ge 10 ] || { echo '35-type-coverage: too few fixture types' >&2; exit 1; }
echo "35-type-coverage: ok ($count fixture types)"
exit 0
