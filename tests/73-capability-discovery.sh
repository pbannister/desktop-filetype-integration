#!/bin/sh
#
# Test capability evidence coverage, PDF fixtures, local discovery, inspection,
# assessment comparisons and recommendation scenarios.
#
# Tier: portable (the binary, jq, and the fixture files).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool jq

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

fail() {
    echo "73-capability-discovery: $1" >&2
    exit 1
}

fixtures=$(find "$REPOSITORY_ROOT/dataflow.in/capability-fixtures" -name '*.pdf' | wc -l | tr -d ' ')
expectations=$(find "$REPOSITORY_ROOT/dataflow.in/capability-expectations" -name '*.json' | wc -l | tr -d ' ')
[ "$fixtures" -ge 11 ] || fail 'fewer than 11 PDF fixtures'
[ "$expectations" -eq "$fixtures" ] || fail 'fixture and expectation counts differ'

"$REPOSITORY_ROOT/dataflow.out/build/capability-evidence-test" >/dev/null
"$REPOSITORY_ROOT/dataflow.out/build/pdf-inspect-test" >/dev/null
"$REPOSITORY_ROOT/dataflow.out/build/local-discovery-test" >/dev/null

"$FILETYPE" catalog coverage --mime application/pdf --json > "$DIRECTORY_TEST/coverage.json" \
    || fail 'coverage report failed'
jq -e '.distinct_claims == 25 and
       .claims_with_documented_evidence == 25 and
       .claims_with_tested_evidence >= 4 and
       .curated_only_claims == 0 and
       (.missing_evidence | length) == 0 and
       (.missing_references | length) == 0 and
       (.conflicting_claims | length) == 0 and
       (.version_mismatches | length) == 0 and
       (.actions | length) == 15' "$DIRECTORY_TEST/coverage.json" >/dev/null \
    || fail 'coverage report numbers are wrong'

"$FILETYPE" catalog evidence poppler-utils --action extract-text --json \
    > "$DIRECTORY_TEST/evidence.json" || fail 'evidence report failed'
jq -e '.claims[0] | .application == "poppler-utils" and
       .action == "extract-text" and .has_tested_pass == true and
       (.records | map(.classification) | index("documented") != null) and
       (.records | map(.classification) | index("tested") != null)' \
    "$DIRECTORY_TEST/evidence.json" >/dev/null || fail 'evidence report is incomplete'

"$FILETYPE" catalog evidence poppler-utils --action extract-text \
    | grep -q 'Source:' || fail 'text evidence did not print the source'
"$FILETYPE" catalog research --missing-evidence --mime application/pdf --json \
    | jq -e '.mode == "missing-evidence" and .missing_evidence == []' >/dev/null \
    || fail 'research report did not report complete coverage'

"$FILETYPE" inspect --json "$REPOSITORY_ROOT/dataflow.in/capability-fixtures/pdf-selectable-text.pdf" \
    > "$DIRECTORY_TEST/inspect-text.json" || fail 'selectable text inspection failed'
jq -e '.properties.page_count == 1 and .text_layer.status == "present" and
       .sampling.complete == true' "$DIRECTORY_TEST/inspect-text.json" >/dev/null \
    || fail 'selectable text inspection is wrong'
"$FILETYPE" inspect --json "$REPOSITORY_ROOT/dataflow.in/capability-fixtures/pdf-scanned-page.pdf" \
    | jq -e '.text_layer.status == "absent" and .properties.embedded_images == 1' >/dev/null \
    || fail 'scanned page inspection is wrong'
"$FILETYPE" inspect --json "$REPOSITORY_ROOT/dataflow.in/capability-fixtures/pdf-mixed-content.pdf" \
    | jq -e '.text_layer.status == "mixed" and .properties.page_count == 2' >/dev/null \
    || fail 'mixed document inspection is wrong'
"$FILETYPE" inspect --json --max-pages 1 \
    "$REPOSITORY_ROOT/dataflow.in/capability-fixtures/pdf-multiple-pages.pdf" \
    | jq -e '.status == "partial" and .sampling.complete == false and
           .sampling.pages_examined == 1 and .properties.page_count == 3' >/dev/null \
    || fail 'inspection limits were not reported honestly'

DIRECTORY_FAKE="$DIRECTORY_TEST/fakebin"
mkdir -p "$DIRECTORY_FAKE"
cat > "$DIRECTORY_FAKE/pdftotext" <<'SH'
#!/bin/sh
echo "pdftotext version 99.1"
SH
chmod 755 "$DIRECTORY_FAKE/pdftotext"
FILE_CACHE="$DIRECTORY_TEST/observations.json"
PATH="$DIRECTORY_FAKE" "$FILETYPE" capabilities discover --mime application/pdf \
    --results "$FILE_CACHE" --json > "$DIRECTORY_TEST/discover-one.json" \
    || fail 'local discovery failed'
jq -e '.cache_path | endswith("observations.json")' "$DIRECTORY_TEST/discover-one.json" >/dev/null \
    || fail 'discovery report omitted the cache path'
jq -e '.observations[] | select(.application == "poppler-utils" and .action == "extract-text")
       | .status == "available" and (.components[0].version | contains("99.1"))' \
    "$DIRECTORY_TEST/discover-one.json" >/dev/null \
    || fail 'discovery did not find the fake pdftotext'
PATH="$DIRECTORY_FAKE" "$FILETYPE" capabilities status --mime application/pdf --json \
    > "$DIRECTORY_TEST/status.json" || fail 'status failed'
jq -e '.observations | any(.application == "poppler-utils" and .action == "extract-text" and
       .status == "available")' "$DIRECTORY_TEST/status.json" >/dev/null \
    || fail 'status did not read the cache'
rm "$DIRECTORY_FAKE/pdftotext"
PATH="$DIRECTORY_FAKE" "$FILETYPE" capabilities discover --mime application/pdf \
    --results "$FILE_CACHE" --json > "$DIRECTORY_TEST/discover-two.json" \
    || fail 'second local discovery failed'
jq -e '.observations[] | select(.application == "poppler-utils" and .action == "extract-text")
       | .status == "unavailable" and (.missing_components | index("pdftotext") != null)' \
    "$DIRECTORY_TEST/discover-two.json" >/dev/null \
    || fail 'discovery did not invalidate the removed component'

"$FILETYPE" capabilities verify --mime application/pdf --json > "$DIRECTORY_TEST/verify.json" \
    || fail 'capability verification failed'
jq -e '.checks | length >= 7 and
       any(.[]; .application == "poppler-utils" and .action == "extract-text" and
           .outcome == "passed") and
       any(.[]; .application == "poppler-utils" and .action == "extract-images") and
       any(.[]; .application == "ghostscript" and .action == "render-pages")' \
    "$DIRECTORY_TEST/verify.json" >/dev/null || fail 'verification report is missing checks'

"$FILETYPE" apps --compare org.kde.okular,com.github.xournalpp.xournalpp --mime application/pdf --json \
    > "$DIRECTORY_TEST/compare.json" || fail 'apps --compare failed'
jq -e '.applications | length == 2 and
       (.[0].capabilities | map(.action) | index("annotate") != null) and
       (.[0].capabilities[0] | has("local") and has("evidence_report"))' \
    "$DIRECTORY_TEST/compare.json" >/dev/null || fail 'compare report is wrong'

FILE_SCENARIOS="$DIRECTORY_TEST/scenarios.json"
FILETYPE_EXECUTABLE="$FILETYPE" \
    sh "$REPOSITORY_ROOT/scripts/capability-scenarios.sh" "$FILE_SCENARIOS" >/dev/null \
    || fail 'scenario run failed'
jq -e '.total >= 20 and .unmet == 0 and .suitable_first >= 20 and
       .suitable_top3 >= 20 and .missing_explanations == 0' "$FILE_SCENARIOS" >/dev/null \
    || fail 'scenario report did not meet the pilot targets'

echo '73-capability-discovery: ok'
exit 0
