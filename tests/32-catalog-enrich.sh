#!/bin/sh
#
# Test catalog homepage enrichment: worker concurrency, usage errors, and
# writing homepages into the catalog. A fake curl records concurrent workers.
#
# Tier: tool-gated (jq, flock, and the staged program; the fake curl is on PATH).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool jq
skip_unless_tool flock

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
exec 9>> "$state/lock"
flock 9
touch "$state/active/$$"
count=$(find "$state/active" -mindepth 1 -maxdepth 1 | wc -l | tr -d ' ')
maximum=0
if [ -f "$state/max" ]; then
    maximum=$(cat "$state/max")
fi
if [ "$count" -gt "$maximum" ]; then
    echo "$count" > "$state/max"
fi
flock -u 9
sleep 0.3
flock 9
rm -f "$state/active/$$"
flock -u 9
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

cp "$FILE_CATALOG" "$DIRECTORY_TEST/original.json"
set +e
PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" \
    -- --dry-run > "$DIRECTORY_TEST/rejected.txt" 2>&1
status=$?
set -e
[ -z "$(find "$DIRECTORY_FAKE_STATE/requests" -type f -print -quit)" ] \
    || fail 'a misplaced --dry-run triggered requests'
cmp -s "$FILE_CATALOG" "$DIRECTORY_TEST/original.json" \
    || fail 'a misplaced --dry-run changed the catalog'
[ "$status" -eq 2 ] || fail "a misplaced --dry-run exited $status, expected 2"

PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" \
    --workers 2 --dry-run --json > "$DIRECTORY_TEST/report.json" 2> "$DIRECTORY_TEST/progress.txt" \
    || fail 'catalog-enrich dry run failed'
[ "$(grep -c '^catalog-enrich: checked [0-9]* of 6, found [0-9]*, failed [0-9]*, elapsed [0-9]*s$' \
    "$DIRECTORY_TEST/progress.txt")" -eq 6 ] \
    || fail 'catalog-enrich did not report six progress lines with found and failed counts'
grep -q '^catalog-enrich: checked 6 of 6, found 6, failed 0, elapsed [0-9]*s$' \
    "$DIRECTORY_TEST/progress.txt" || fail 'catalog-enrich progress did not reach 6 of 6 found'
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

for worker_count in 0 -1 257 2147483648 999999999999; do
    set +e
    "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" --workers "$worker_count" \
        --dry-run >/dev/null 2>&1
    status=$?
    set -e
    [ "$status" -eq 2 ] || fail "--workers $worker_count exited $status, expected 2"
done
set +e
"$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" --dry-run --source \
    >/dev/null 2>&1
status_source_missing=$?
"$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" --dry-run --source github \
    >/dev/null 2>&1
status_source_unknown=$?
set -e
[ "$status_source_missing" -eq 2 ] \
    || fail "--source without a value exited $status_source_missing, expected 2"
[ "$status_source_unknown" -eq 2 ] \
    || fail "--source github exited $status_source_unknown, expected 2"
set +e
"$FILETYPE" catalog-enrich --catalog --dry-run >/dev/null 2>&1
status_catalog_missing=$?
"$FILETYPE" catalog-enrich --catalog= --dry-run >/dev/null 2>&1
status_catalog_empty=$?
set -e
[ "$status_catalog_missing" -eq 2 ] \
    || fail "--catalog without a value exited $status_catalog_missing, expected 2"
[ "$status_catalog_empty" -eq 2 ] \
    || fail "empty --catalog exited $status_catalog_empty, expected 2"
printf '%s\n' '{"schema":1,"applications":[]}' > "$DIRECTORY_TEST/-dash-catalog.json"
if ! (cd "$DIRECTORY_TEST" && "$FILETYPE" catalog-enrich --catalog=-dash-catalog.json \
        --dry-run --json > "$DIRECTORY_TEST/dash-catalog.json"); then
    fail 'an inline dash-prefixed catalog path was rejected'
fi
jq -e '.candidates == 0 and .dry_run == true' \
    "$DIRECTORY_TEST/dash-catalog.json" >/dev/null \
    || fail 'the inline dash-prefixed catalog report is wrong'

FILE_BATCH_CATALOG="$DIRECTORY_TEST/batch-catalog.json"
write_batch_catalog() {
    {
        printf '{"schema": 1, "applications": [\n'
        number=1
        count_batch=${2:-30}
        while [ "$number" -le "$count_batch" ]; do
            if [ "$number" -gt 1 ]; then
                printf ',\n'
            fi
            printf '  {"id": "org.example.Batch%s", "name": "Batch %s", "purpose": "Views example files.", "kind": "gui", "maturity": "stable", "popularity": 50, "usefulness": "general", "roles": ["view"], "handles": {"categories": ["text"]}, "install": {"flatpak": "org.example.Batch%s"}}' \
                "$number" "$number" "$number"
            number=$((number + 1))
        done
        printf '\n]}\n'
    } > "$1"
}
write_batch_catalog "$FILE_BATCH_CATALOG"
PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_BATCH_CATALOG" \
    --workers 2 --json > "$DIRECTORY_TEST/report-batch.json" 2> "$DIRECTORY_TEST/batch-progress.txt" \
    || fail 'batched catalog-enrich failed'
grep -q '^catalog-enrich: batch 1 of 2 done (25 checked, 25 found, catalog updated)$' \
    "$DIRECTORY_TEST/batch-progress.txt" || fail 'the first batch did not report its status'
grep -q '^catalog-enrich: batch 2 of 2 done (5 checked, 5 found, catalog updated)$' \
    "$DIRECTORY_TEST/batch-progress.txt" || fail 'the second batch did not report its status'
jq -e '.found == 30 and (.failed | length) == 0' "$DIRECTORY_TEST/report-batch.json" >/dev/null \
    || fail 'the batched report is wrong'
jq -e '[.applications[] | select(.homepage != null)] | length == 30' "$FILE_BATCH_CATALOG" \
    >/dev/null || fail 'not every batched homepage was written'

DIRECTORY_FAKEBIN_KILL="$DIRECTORY_TEST/fakebin-kill"
mkdir -p "$DIRECTORY_FAKEBIN_KILL"
cat > "$DIRECTORY_FAKEBIN_KILL/curl" <<'SH'
#!/bin/sh
url=
for argument do
    url=$argument
done
case "$url" in
    *Batch30) kill -KILL "$PPID"; exit 1 ;;
esac
printf '"homepage":"https://example.org/%s"\n' "${url##*/}"
SH
chmod 755 "$DIRECTORY_FAKEBIN_KILL/curl"
write_batch_catalog "$FILE_BATCH_CATALOG"
set +e
PATH="$DIRECTORY_FAKEBIN_KILL:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_BATCH_CATALOG" \
    --state "$DIRECTORY_TEST/kill-state.json" --workers 1 --json >/dev/null 2>&1
status_interrupted=$?
set -e
[ "$status_interrupted" -ne 0 ] || fail 'the interrupted run reported success'
jq -e '([.applications[] | select(.homepage != null)] | length == 25) and
       (.applications[0].homepage == "https://example.org/org.example.Batch1")' \
    "$FILE_BATCH_CATALOG" >/dev/null \
    || fail 'an interrupted run did not keep its finished batch'

DIRECTORY_FAKEBIN_EMPTY="$DIRECTORY_TEST/fakebin-empty"
mkdir -p "$DIRECTORY_FAKEBIN_EMPTY"
printf '#!/bin/sh\nexit 0\n' > "$DIRECTORY_FAKEBIN_EMPTY/curl"
chmod 755 "$DIRECTORY_FAKEBIN_EMPTY/curl"
FILE_AGE_CATALOG="$DIRECTORY_TEST/age-catalog.json"
write_batch_catalog "$FILE_AGE_CATALOG" 4
FILE_AGE_STATE="$DIRECTORY_TEST/age-state.json"
now_age=$(date +%s)
printf '{"version": 1, "checks": {"flathub:org.example.Batch1": {"checked": %s, "found": false},\n' \
    "$now_age" > "$FILE_AGE_STATE"
printf '  "flathub:org.example.Batch2": {"checked": %s, "found": false},\n' \
    "$((now_age - 10 * 86400))" >> "$FILE_AGE_STATE"
printf '  "flathub:org.example.Batch3": {"checked": %s, "found": false}}}\n' \
    "$((now_age - 40 * 86400))" >> "$FILE_AGE_STATE"
age_candidates() {
    PATH="$DIRECTORY_FAKEBIN_EMPTY:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_AGE_CATALOG" \
        --state "$FILE_AGE_STATE" --dry-run --json "$@" 2>/dev/null \
        | jq -r '.candidates'
}
[ "$(age_candidates --older-than day)" -eq 3 ] || fail '--older-than day selected the wrong entries'
[ "$(age_candidates --older-than week)" -eq 3 ] || fail '--older-than week selected the wrong entries'
[ "$(age_candidates --older-than month)" -eq 2 ] || fail '--older-than month selected the wrong entries'
[ "$(age_candidates --older-than any)" -eq 4 ] || fail '--older-than any selected the wrong entries'
[ "$(age_candidates)" -eq 3 ] || fail 'the default --older-than is not a week'
set +e
"$FILETYPE" catalog-enrich --catalog "$FILE_AGE_CATALOG" --older-than fortnight --dry-run \
    >/dev/null 2> "$DIRECTORY_TEST/older-error.txt"
status_older_than=$?
set -e
[ "$status_older_than" -eq 2 ] || fail "an unknown --older-than exited $status_older_than, expected 2"
grep -q 'day, week, month, or any' "$DIRECTORY_TEST/older-error.txt" \
    || fail 'the --older-than error does not list the accepted values'
grep -q -- '--older-than day' "$DIRECTORY_TEST/older-error.txt" \
    || fail 'the --older-than error does not give an example fix'

FILE_LIMIT_CATALOG="$DIRECTORY_TEST/limit-catalog.json"
write_batch_catalog "$FILE_LIMIT_CATALOG" 60
FILE_LIMIT_STATE="$DIRECTORY_TEST/limit-state.json"
PATH="$DIRECTORY_FAKEBIN_EMPTY:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_LIMIT_CATALOG" \
    --state "$FILE_LIMIT_STATE" --dry-run --json > "$DIRECTORY_TEST/limit-default.json" 2>/dev/null \
    || fail 'catalog-enrich with the default limit failed'
jq -e '.candidates == 50' "$DIRECTORY_TEST/limit-default.json" >/dev/null \
    || fail 'the default limit is not 50 entries'
PATH="$DIRECTORY_FAKEBIN_EMPTY:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_LIMIT_CATALOG" \
    --state "$FILE_LIMIT_STATE" --limit 2 --dry-run --json > "$DIRECTORY_TEST/limit-two.json" 2>/dev/null \
    || fail 'catalog-enrich with --limit 2 failed'
jq -e '.candidates == 2' "$DIRECTORY_TEST/limit-two.json" >/dev/null \
    || fail '--limit 2 did not select two entries'
PATH="$DIRECTORY_FAKEBIN_EMPTY:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_LIMIT_CATALOG" \
    --state "$FILE_LIMIT_STATE" --no-limit --dry-run --json > "$DIRECTORY_TEST/limit-none.json" 2>/dev/null \
    || fail 'catalog-enrich with --no-limit failed'
jq -e '.candidates == 60' "$DIRECTORY_TEST/limit-none.json" >/dev/null \
    || fail '--no-limit did not select every entry'
set +e
"$FILETYPE" catalog-enrich --catalog "$FILE_LIMIT_CATALOG" --limit 0 --dry-run >/dev/null \
    2> "$DIRECTORY_TEST/limit-error.txt"
status_limit_zero=$?
"$FILETYPE" catalog-enrich --catalog "$FILE_LIMIT_CATALOG" --limit 2 --no-limit --dry-run \
    >/dev/null 2>&1
status_limit_both=$?
set -e
[ "$status_limit_zero" -eq 2 ] || fail "--limit 0 exited $status_limit_zero, expected 2"
grep -q -- '--limit 50' "$DIRECTORY_TEST/limit-error.txt" \
    || fail 'the --limit 0 error does not give the fix --limit 50'
[ "$status_limit_both" -eq 2 ] || fail "--limit with --no-limit exited $status_limit_both, expected 2"

write_batch_catalog "$FILE_BATCH_CATALOG"
cp "$FILE_BATCH_CATALOG" "$DIRECTORY_TEST/empty-before.json"
FILE_EMPTY_STATE="$DIRECTORY_TEST/empty-state.json"
PATH="$DIRECTORY_FAKEBIN_EMPTY:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_BATCH_CATALOG" \
    --state "$FILE_EMPTY_STATE" --workers 4 --json > "$DIRECTORY_TEST/report-empty.json" 2>/dev/null \
    || fail 'catalog-enrich with no homepages failed'
cmp -s "$FILE_BATCH_CATALOG" "$DIRECTORY_TEST/empty-before.json" \
    || fail 'a run that found nothing rewrote the catalog'
jq -e '(.checks | length) == 30 and ([.checks[] | select(.found == false)] | length) == 30' \
    "$FILE_EMPTY_STATE" >/dev/null || fail 'the check state did not record every miss'

# A site that never answered is not a check: the next run tries it again.
DIRECTORY_FAKEBIN_OFFLINE="$DIRECTORY_TEST/fakebin-offline"
mkdir -p "$DIRECTORY_FAKEBIN_OFFLINE"
cat > "$DIRECTORY_FAKEBIN_OFFLINE/curl" <<'SH'
#!/bin/sh
for argument do
    url=$argument
done
case "$url" in
    *Batch1) echo 'curl: (22) The requested URL returned error: 404' >&2; exit 22 ;;
    *Batch2) echo 'curl: (22) The requested URL returned error: 429' >&2; exit 22 ;;
    *Batch3) echo 'curl: (6) Could not resolve host: flathub.org' >&2; exit 6 ;;
    *) exit 0 ;;
esac
SH
chmod 755 "$DIRECTORY_FAKEBIN_OFFLINE/curl"
FILE_OFFLINE_CATALOG="$DIRECTORY_TEST/offline-catalog.json"
write_batch_catalog "$FILE_OFFLINE_CATALOG" 4
FILE_OFFLINE_STATE="$DIRECTORY_TEST/offline-state.json"
PATH="$DIRECTORY_FAKEBIN_OFFLINE:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_OFFLINE_CATALOG" \
    --state "$FILE_OFFLINE_STATE" --json > "$DIRECTORY_TEST/report-offline.json" \
    2> "$DIRECTORY_TEST/offline-progress.txt" || fail 'catalog-enrich with unreachable sites failed'
jq -e '.unreachable == ["org.example.Batch2", "org.example.Batch3"] and (.failed | length) == 4' \
    "$DIRECTORY_TEST/report-offline.json" >/dev/null || fail 'the unreachable entries are wrong'
jq -e '(.checks | keys) == ["flathub:org.example.Batch1", "flathub:org.example.Batch4"]' \
    "$FILE_OFFLINE_STATE" >/dev/null || fail 'an unreachable site was recorded as checked'
grep -q '^catalog-enrich: batch 1 of 1 done (4 checked, 0 found, 2 unreachable)$' \
    "$DIRECTORY_TEST/offline-progress.txt" || fail 'the batch line did not count unreachable sites'
mkdir -p "$DIRECTORY_TEST/no-curl"
set +e
PATH="$DIRECTORY_TEST/no-curl" "$FILETYPE" catalog-enrich --catalog "$FILE_OFFLINE_CATALOG" \
    --state "$DIRECTORY_TEST/no-curl-state.json" > "$DIRECTORY_TEST/no-curl.out" 2>&1
status_no_curl=$?
set -e
[ "$status_no_curl" -eq 1 ] || fail "catalog-enrich without curl exited $status_no_curl, expected 1"
grep -q 'Could not fetch homepages because curl is not installed' "$DIRECTORY_TEST/no-curl.out" \
    || fail 'the missing curl was not reported'
[ ! -e "$DIRECTORY_TEST/no-curl-state.json" ] || fail 'a run without curl recorded checks'

env -u FILETYPE_CATALOG_FILE "$FILETYPE" catalog-enrich --status --json \
    --state "$DIRECTORY_TEST/discover-state.json" > "$DIRECTORY_TEST/discover.json" \
    || fail 'catalog-enrich --status with a discovered catalog failed'
jq -e '.path | contains("/../") | not' "$DIRECTORY_TEST/discover.json" >/dev/null \
    || fail 'the discovered catalog path contains a .. segment'

DIRECTORY_FAKEBIN_NETWORK="$DIRECTORY_TEST/fakebin-network"
mkdir -p "$DIRECTORY_FAKEBIN_NETWORK"
cat > "$DIRECTORY_FAKEBIN_NETWORK/curl" <<'SH'
#!/bin/sh
: > "$FILETYPE_NETWORK_MARKER"
exit 99
SH
chmod 755 "$DIRECTORY_FAKEBIN_NETWORK/curl"
export FILETYPE_NETWORK_MARKER="$DIRECTORY_TEST/network-used"
PATH="$DIRECTORY_FAKEBIN_NETWORK:$PATH" "$FILETYPE" catalog-enrich --status \
    --catalog "$FILE_BATCH_CATALOG" --state "$FILE_EMPTY_STATE" --json \
    > "$DIRECTORY_TEST/status.json" || fail 'catalog-enrich --status failed'
[ ! -e "$FILETYPE_NETWORK_MARKER" ] || fail '--status made a network request'
jq -e '.entries == 30 and .homepages_missing == 30 and .homepages_present == 0 and
       .source.eligible == 30 and .source.never_checked == 0 and
       .source.checked_within_day == 30 and .state.records == 30' \
    "$DIRECTORY_TEST/status.json" >/dev/null || fail 'the status report is wrong'
PATH="$DIRECTORY_FAKEBIN_NETWORK:$PATH" "$FILETYPE" catalog-enrich --status \
    --catalog "$FILE_BATCH_CATALOG" --state "$FILE_EMPTY_STATE" > "$DIRECTORY_TEST/status.txt" \
    || fail 'catalog-enrich --status text report failed'
grep -q '^flathub: 30 eligible' "$DIRECTORY_TEST/status.txt" \
    || fail 'the text status report is missing the source line'
[ ! -e "$FILETYPE_NETWORK_MARKER" ] || fail 'the text --status report made a network request'
PATH="$DIRECTORY_FAKEBIN_NETWORK:$PATH" "$FILETYPE" catalog-enrich --help \
    > "$DIRECTORY_TEST/help.txt" || fail 'catalog-enrich --help failed'
for option_name in --status --limit --no-limit --older-than --workers --state; do
    grep -q -- "$option_name" "$DIRECTORY_TEST/help.txt" \
        || fail "catalog-enrich --help does not name $option_name"
done
grep -q '^Example:$' "$DIRECTORY_TEST/help.txt" || fail 'catalog-enrich --help has no example'
[ ! -e "$FILETYPE_NETWORK_MARKER" ] || fail 'catalog-enrich --help made a network request'

DIRECTORY_FAKEBIN_LARGE="$DIRECTORY_TEST/fakebin-large"
mkdir -p "$DIRECTORY_FAKEBIN_LARGE"
cat > "$DIRECTORY_FAKEBIN_LARGE/curl" <<'SH'
#!/bin/sh
printf '"homepage":"https://example.org/large"\n'
head -c 17000000 /dev/zero
SH
chmod 755 "$DIRECTORY_FAKEBIN_LARGE/curl"
PATH="$DIRECTORY_FAKEBIN_LARGE:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" \
    --workers 2 --dry-run --json > "$DIRECTORY_TEST/report-large.json" \
    || fail 'catalog-enrich with an over-limit response failed'
jq -e '.found == 0 and (.failed | length) == 6' "$DIRECTORY_TEST/report-large.json" >/dev/null \
    || fail 'an over-limit response was accepted as a homepage'

rm -rf "$DIRECTORY_FAKE_STATE"
mkdir -p "$DIRECTORY_FAKE_STATE/active" "$DIRECTORY_FAKE_STATE/requests"
rm -rf "$DIRECTORY_FAKE_STATE"
mkdir -p "$DIRECTORY_FAKE_STATE/active" "$DIRECTORY_FAKE_STATE/requests"
PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" \
    --workers full --dry-run --json --state "$DIRECTORY_TEST/full-state.json" \
    > "$DIRECTORY_TEST/report-full.json" || fail 'catalog-enrich with --workers full failed'
maximum=$(cat "$DIRECTORY_FAKE_STATE/max")
[ "$maximum" -eq 6 ] || fail "--workers full ran $maximum requests at once, expected 6"
chmod 600 "$FILE_CATALOG"
rm -rf "$DIRECTORY_FAKE_STATE"
mkdir -p "$DIRECTORY_FAKE_STATE/active" "$DIRECTORY_FAKE_STATE/requests"
PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_CATALOG" \
    --workers 6 --json > "$DIRECTORY_TEST/report-write.json" \
    || fail 'catalog-enrich write failed'
[ "$(stat -c '%a' "$FILE_CATALOG")" = "600" ] \
    || fail 'the catalog file mode changed during enrichment'
jq -e '.dry_run == false and .found == 6' "$DIRECTORY_TEST/report-write.json" >/dev/null \
    || fail 'the write report is wrong'
jq -e '.applications[] | select(.id == "org.example.App1") |
       .homepage == "https://example.org/org.example.App1"' "$FILE_CATALOG" >/dev/null \
    || fail 'the found homepage was not written to the catalog'
jq -e '.applications[] | select(.id == "org.example.Existing") |
       .homepage == "https://existing.example/"' "$FILE_CATALOG" >/dev/null \
    || fail 'an existing homepage was changed'

if [ "$(id -u)" -ne 0 ]; then
    DIRECTORY_READONLY="$DIRECTORY_TEST/readonly"
    mkdir -p "$DIRECTORY_READONLY"
    FILE_RO_CATALOG="$DIRECTORY_READONLY/catalog.json"
    cat > "$FILE_RO_CATALOG" <<'JSON'
{"schema": 1, "applications": [
  {"id": "org.example.Ro", "name": "RO", "purpose": "Views example files.", "kind": "gui",
   "maturity": "stable", "popularity": 50, "usefulness": "general", "roles": ["view"],
   "handles": {"categories": ["text"]}, "install": {"flatpak": "org.example.Ro"}}
]}
JSON
    cp "$FILE_RO_CATALOG" "$DIRECTORY_TEST/readonly-before.json"
    chmod 555 "$DIRECTORY_READONLY"
    set +e
    PATH="$DIRECTORY_FAKEBIN:$PATH" "$FILETYPE" catalog-enrich --catalog "$FILE_RO_CATALOG" \
        --workers 1 --json > "$DIRECTORY_TEST/readonly.out" 2>&1
    status_readonly=$?
    set -e
    chmod 755 "$DIRECTORY_READONLY"
    [ "$status_readonly" -ne 0 ] || fail 'enrichment claimed success without writing the catalog'
    grep -q 'Could not write the catalog' "$DIRECTORY_TEST/readonly.out" \
        || fail 'the write failure was not reported'
    if ! cmp -s "$FILE_RO_CATALOG" "$DIRECTORY_TEST/readonly-before.json"; then
        fail 'the catalog changed despite the write failure'
    fi
fi

set +e
"$FILETYPE" catalog-enrich --catalog "$DIRECTORY_TEST/no-such-catalog.json" --dry-run \
    >/dev/null 2> "$DIRECTORY_TEST/missing-error.txt"
status_missing=$?
set -e
[ "$status_missing" -ne 0 ] || fail 'a missing catalog file reported success'
grep -q 'Could not read the catalog' "$DIRECTORY_TEST/missing-error.txt" \
    || fail 'a missing catalog file did not produce the read message'
grep -q -- '--catalog' "$DIRECTORY_TEST/missing-error.txt" \
    || fail 'the read message does not name --catalog as the fix'

printf '{"schema": 1, "applications": []}\n' > "$HOME/tilde-catalog.json"
"$FILETYPE" catalog-enrich --catalog "~/tilde-catalog.json" --dry-run --json \
    > "$DIRECTORY_TEST/tilde.json" || fail 'catalog-enrich with a ~ path failed'
jq -e '.dry_run == true and .candidates == 0 and (.path | endswith("/tilde-catalog.json"))' \
    "$DIRECTORY_TEST/tilde.json" >/dev/null || fail 'the ~ catalog path was not expanded'

echo '32-catalog-enrich: ok'
exit 0
