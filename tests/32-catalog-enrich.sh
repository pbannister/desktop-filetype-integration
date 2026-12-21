#!/bin/sh
#
# Test catalog homepage enrichment: worker concurrency, usage errors, and
# writing homepages into the catalog. A fake curl records concurrent workers.
#
# Tier: portable (jq and the staged program; the fake curl is on PATH).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool jq

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

fail() {
    echo "32-catalog-enrich: $1" >&2
    exit 1
}

DIRECTORY_FAKEBIN="$DIRECTORY_TEST/fakebin"
DIRECTORY_FAKE_STATE="$DIRECTORY_TEST/fake-state"
mkdir -p "$DIRECTORY_FAKEBIN" "$DIRECTORY_FAKE_STATE/active" \
         "$DIRECTORY_FAKE_STATE/requests"
cat > "$DIRECTORY_FAKEBIN/curl" <<'SH'
#!/bin/sh
set -eu
url=
for argument do
    url=$argument
done
id=${url##*/}
state=${FILETYPE_FAKE_CURL_STATE:?}
: > "$state/requests/$$"
while ! mkdir "$state/lock" 2>/dev/null; do
    sleep 0.01
done
touch "$state/active/$$"
count=$(find "$state/active" -mindepth 1 -maxdepth 1 | wc -l | tr -d ' ')
maximum=0
if [ -f "$state/max" ]; then
    maximum=$(cat "$state/max")
fi
if [ "$count" -gt "$maximum" ]; then
    echo "$count" > "$state/max"
fi
rmdir "$state/lock"
sleep 0.3
while ! mkdir "$state/lock" 2>/dev/null; do
    sleep 0.01
done
rm -f "$state/active/$$"
rmdir "$state/lock"
printf '"homepage":"https://example.org/%s"\n' "$id"
SH
chmod 755 "$DIRECTORY_FAKEBIN/curl"
export FILETYPE_FAKE_CURL_STATE="$DIRECTORY_FAKE_STATE"

FILE_CATALOG="$DIRECTORY_TEST/catalog.json"
{
    printf '{\n  "schema": 1,\n  "applications": [\n'
    number=1
    while [ "$number" -le 6 ]; do
        if [ "$number" -gt 1 ]; then
            printf ',\n'
        fi
        printf '    {"id": "org.example.App%s", "name": "App %s", "purpose": "Views example files.", "kind": "gui", "maturity": "stable", "popularity": 50, "usefulness": "general", "roles": ["view"], "handles": {"categories": ["text"]}, "install": {"flatpak": "org.example.App%s"}}' \
            "$number" "$number" "$number"
        number=$((number + 1))
    done
    printf ',\n'
    printf '    {"id": "org.example.Existing", "name": "Existing", "purpose": "Views example files.", "kind": "gui", "maturity": "stable", "popularity": 50, "usefulness": "general", "roles": ["view"], "handles": {"categories": ["text"]}, "homepage": "https://existing.example/", "install": {"flatpak": "org.example.Existing"}}\n'
    printf '  ]\n}\n'
} > "$FILE_CATALOG"

PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" \
    --workers 2 --dry-run --json > "$DIRECTORY_TEST/report.json" \
    || fail 'catalog-enrich dry run failed'
jq -e '.schema == 1 and .dry_run == true and .candidates == 6 and .found == 6 and
       (.failed | length) == 0 and (.homepages | length) == 6' \
    "$DIRECTORY_TEST/report.json" >/dev/null \
    || fail 'the dry-run report is wrong'
maximum=$(cat "$DIRECTORY_FAKE_STATE/max")
[ "$maximum" -eq 2 ] || fail "enrichment ran $maximum workers concurrently, expected 2"
requests=$(find "$DIRECTORY_FAKE_STATE/requests" -mindepth 1 -maxdepth 1 | wc -l | tr -d ' ')
[ "$requests" -eq 6 ] || fail "enrichment made $requests requests, expected 6"
if grep -q 'example.org' "$FILE_CATALOG"; then
    fail 'a dry run modified the catalog'
fi

for worker_count in 0 -1; do
    set +e
    "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" --workers "$worker_count" \
        --dry-run >/dev/null 2>&1
    status=$?
    set -e
    [ "$status" -eq 2 ] || fail "--workers $worker_count exited $status, expected 2"
done

rm -rf "$DIRECTORY_FAKE_STATE"
mkdir -p "$DIRECTORY_FAKE_STATE/active" "$DIRECTORY_FAKE_STATE/requests"
PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" \
    --workers 6 --json > "$DIRECTORY_TEST/report-write.json" \
    || fail 'catalog-enrich write failed'
jq -e '.dry_run == false and .found == 6' "$DIRECTORY_TEST/report-write.json" >/dev/null \
    || fail 'the write report is wrong'
jq -e '.applications[] | select(.id == "org.example.App1") |
       .homepage == "https://example.org/org.example.App1"' "$FILE_CATALOG" >/dev/null \
    || fail 'the found homepage was not written to the catalog'
jq -e '.applications[] | select(.id == "org.example.Existing") |
       .homepage == "https://existing.example/"' "$FILE_CATALOG" >/dev/null \
    || fail 'an existing homepage was changed'

echo '32-catalog-enrich: ok'
exit 0
