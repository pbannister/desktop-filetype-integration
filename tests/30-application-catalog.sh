#!/bin/sh
#
# Test the curated catalog, its schema validation, its matching, and the
# ranking that puts installed applications first.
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

"$REPOSITORY_ROOT/dataflow.out/build/application-catalog-test" >/dev/null

"$FILETYPE" catalog validate | grep -q 'Catalog valid' \
    || { echo '30-application-catalog: catalog validate failed' >&2; exit 1; }
"$FILETYPE" catalog search gimp --json > "$DIRECTORY_TEST/search.json"
jq -e '.applications | map(.id) | index("org.gimp.GIMP") != null' \
    "$DIRECTORY_TEST/search.json" >/dev/null \
    || { echo '30-application-catalog: catalog search missed GIMP' >&2; exit 1; }
"$FILETYPE" catalog show org.gimp.GIMP | grep -q 'Raster image editor' \
    || { echo '30-application-catalog: catalog show missed the purpose' >&2; exit 1; }
"$FILETYPE" catalog stats --json > "$DIRECTORY_TEST/stats.json"
jq -e '.catalog.applications >= 150 and .catalog.mime_patterns >= 40 and .catalog.extensions >= 150' \
    "$DIRECTORY_TEST/stats.json" >/dev/null \
    || { echo '30-application-catalog: catalog stats are too small' >&2; exit 1; }

# A malformed catalog is refused with the offending entry named.
cat > "$DIRECTORY_TEST/bad.json" <<'JSON'
{"schema": 1, "applications": [{
  "id": "bad.app", "name": "Bad", "purpose": "Bad entry", "kind": "gui",
  "maturity": "ancient", "popularity": 10, "usefulness": "general",
  "handles": {"categories": ["text"]}, "install": {}
}]}
JSON
set +e
FILETYPE_CATALOG_FILE="$DIRECTORY_TEST/bad.json" "$FILETYPE" catalog validate \
    > "$DIRECTORY_TEST/bad.out" 2>&1
status=$?
set -e
[ "$status" -ne 0 ] || { echo '30-application-catalog: malformed catalog accepted' >&2; exit 1; }
grep -q 'maturity' "$DIRECTORY_TEST/bad.out" \
    || { echo '30-application-catalog: error did not name maturity' >&2; exit 1; }

echo '30-application-catalog: ok'
exit 0
