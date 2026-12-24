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
"$REPOSITORY_ROOT/dataflow.out/build/capability-evidence-test" >/dev/null
"$REPOSITORY_ROOT/dataflow.out/build/capability-actions-test" >/dev/null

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

"$FILETYPE" catalog show pdfarranger --json > "$DIRECTORY_TEST/arranger.json"
jq -e '.application.capabilities | any(.mime == "application/pdf" and .action == "reorder-pages"
    and .evidence == "curated" and .support == "native" and (.detail | length > 0))' \
    "$DIRECTORY_TEST/arranger.json" >/dev/null || fail_test 30-application-catalog 'missing page operation'
for change in '.action = "unknown"' '.mime = "image/png"' '.support = "probably"' \
    '.detail = " "' '.evidence = "tested"'; do
    jq "{schema:1, applications:[.application]} | .applications[0].capabilities[0] |= ($change)" \
        "$DIRECTORY_TEST/arranger.json" > "$DIRECTORY_TEST/bad.json"
    if FILETYPE_CATALOG_FILE="$DIRECTORY_TEST/bad.json" "$FILETYPE" catalog validate \
        > "$DIRECTORY_TEST/bad.out" 2>&1; then
        fail_test 30-application-catalog "accepted capability: $change"
    fi
    grep -q 'capabilities' "$DIRECTORY_TEST/bad.out" || fail_test 30-application-catalog 'wrong error'
done

# Evidence records are validated against the catalog and can be overridden.
cat > "$DIRECTORY_TEST/evidence-orphan.json" <<'JSON'
{"schema": 1, "records": [{
  "id": "orphan-record",
  "claim": {
    "application": "missing.app",
    "mime": "application/pdf",
    "action": "extract-text"
  },
  "classification": "curated",
  "summary": "A claim with no catalog application.",
  "versions": ["all"],
  "conditions": [],
  "dependencies": [],
  "limitations": [],
  "review": {
    "status": "reviewed",
    "date": "2026-12-24",
    "unresolved_discrepancies": [],
    "supersedes": []
  }
}]}
JSON
if FILETYPE_CAPABILITY_EVIDENCE_FILE="$DIRECTORY_TEST/evidence-orphan.json" \
    "$FILETYPE" catalog validate > "$DIRECTORY_TEST/evidence.out" 2>&1; then
    fail_test 30-application-catalog 'accepted an orphaned evidence claim'
fi
grep -q 'orphan' "$DIRECTORY_TEST/evidence.out" \
    || fail_test 30-application-catalog 'orphan evidence error did not name the claim'

# Action definitions reject unknown intent references and can be overridden.
jq '.actions[0].intents = ["teleport"]' \
    "$REPOSITORY_ROOT/sources/data/capability-actions.json" \
    > "$DIRECTORY_TEST/actions-bad.json"
if FILETYPE_CAPABILITY_ACTIONS_FILE="$DIRECTORY_TEST/actions-bad.json" \
    "$FILETYPE" catalog validate > "$DIRECTORY_TEST/actions.out" 2>&1; then
    fail_test 30-application-catalog 'accepted an unknown action intent'
fi
grep -q 'unknown intent teleport' "$DIRECTORY_TEST/actions.out" \
    || fail_test 30-application-catalog 'action intent error did not name the intent'

echo '30-application-catalog: ok'
exit 0
