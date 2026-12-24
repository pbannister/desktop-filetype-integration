#!/bin/sh
#
# Test the About history command and its once-per-day state file.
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

FILE_HISTORY="$XDG_CACHE_HOME/gnome-filetype-integration/about-sites.json"
mkdir -p "$(dirname "$FILE_HISTORY")"
cat > "$FILE_HISTORY" <<'JSON'
{"version": 1, "sites": {
  "https://example.org/a": {"last_checked": "2026-12-20", "checked_at": "2026-12-20T10:00:00+0000", "ok": true, "status": 200, "error": ""},
  "https://example.org/b": {"last_checked": "2026-12-20", "checked_at": "2026-12-20T11:00:00+0000", "ok": false, "status": 404, "error": "Not Found"}
}}
JSON
"$FILETYPE" about-history --json > "$DIRECTORY_TEST/history.json"
jq -e '.schema == 1 and .count == 2 and .history[0].url == "https://example.org/b" and
       .history[0].ok == false and (.path | endswith("about-sites.json"))' \
    "$DIRECTORY_TEST/history.json" >/dev/null \
    || { echo '41-about-history: history document is wrong' >&2; exit 1; }

"$FILETYPE" about-history --limit 1 --json > "$DIRECTORY_TEST/limit.json"
jq -e '.count == 1 and (.history | length) == 1' "$DIRECTORY_TEST/limit.json" >/dev/null \
    || { echo '41-about-history: --limit was not honored' >&2; exit 1; }

set +e
"$FILETYPE" about-history --limit -1 >/dev/null 2>&1
status=$?
set -e
[ "$status" -eq 2 ] || { echo "41-about-history: negative limit exited $status" >&2; exit 1; }

cp "$FILE_HISTORY" "$DIRECTORY_TEST/original.json"
expect_history_preserved() {
    set +e
    "$FILETYPE" about-history "$@" > "$DIRECTORY_TEST/output.txt" 2> "$DIRECTORY_TEST/error.txt"
    status=$?
    set -e
    cmp "$DIRECTORY_TEST/original.json" "$FILE_HISTORY" \
        || fail_test 41-about-history "about-history $* changed the history"
    [ "$status" -eq 2 ] || fail_test 41-about-history "about-history $* exited $status, expected 2"
    [ ! -s "$DIRECTORY_TEST/output.txt" ] || fail_test 41-about-history "about-history $* wrote to stdout"
}
expect_history_preserved --clear --limit 1
expect_history_preserved --limit=0 --clear --json
grep -q -- '--clear removes all entries' "$DIRECTORY_TEST/error.txt" \
    || fail_test 41-about-history 'the error did not explain the scope of --clear'
expect_history_preserved --clear example.org
expect_history_preserved --clear -- --limit
expect_history_preserved --limit 1 extra
grep -q -- 'unexpected argument' "$DIRECTORY_TEST/error.txt" \
    || fail_test 41-about-history 'the error did not identify the unexpected argument'

"$FILETYPE" about-history --clear --json > "$DIRECTORY_TEST/clear.json"
jq -e '.cleared == true and .history == []' "$DIRECTORY_TEST/clear.json" >/dev/null \
    || { echo '41-about-history: clear document is wrong' >&2; exit 1; }
"$FILETYPE" about-history --json | jq -e '.count == 0' >/dev/null \
    || { echo '41-about-history: clear did not empty the history' >&2; exit 1; }

echo '41-about-history: ok'
exit 0
