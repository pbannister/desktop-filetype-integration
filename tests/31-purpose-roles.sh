#!/bin/sh
#
# Test purpose-role validation, Relevant-tab grouping, and source-tree project
# context ranking.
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

"$FILETYPE" catalog validate | grep -q 'Catalog valid' \
    || { echo '31-purpose-roles: catalog validate rejected the shipped catalog' >&2; exit 1; }

BAD_CATALOG="$DIRECTORY_TEST/bad-roles.json"
cat > "$BAD_CATALOG" <<'JSON'
{
  "schema": 1,
  "applications": [
    {
      "id": "bad.purpose",
      "name": "Bad Purpose",
      "purpose": "Raster image editor for retouching and conversion.",
      "kind": "gui",
      "maturity": "stable",
      "popularity": 10,
      "usefulness": "primary",
      "roles": ["view"],
      "handles": {"categories": ["image"]},
      "install": {"apt": "bad-purpose"}
    }
  ]
}
JSON
set +e
FILETYPE_CATALOG_FILE="$BAD_CATALOG" "$FILETYPE" catalog validate \
    > "$DIRECTORY_TEST/bad.out" 2>&1
status=$?
set -e
[ "$status" -ne 0 ] || { echo '31-purpose-roles: inconsistent roles accepted' >&2; exit 1; }
grep -q 'bad.purpose' "$DIRECTORY_TEST/bad.out" \
    || { echo '31-purpose-roles: bad entry not named' >&2; exit 1; }
grep -q 'edit' "$DIRECTORY_TEST/bad.out" \
    || { echo '31-purpose-roles: missing role not named' >&2; exit 1; }

# The unit test covers grouping, GGUF auxiliary placement, and project context.
"$REPOSITORY_ROOT/dataflow.out/build/application-catalog-test" >/dev/null

echo '31-purpose-roles: ok'
exit 0
