#!/bin/sh
#
# Test that scripts/tests-run.sh works when the repository path has spaces.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
DIRECTORY_TEST=$(test_output_directory)

fail() {
    echo "08-tests-run: $1" >&2
    exit 1
}

DIRECTORY_SPACE_REPO="$DIRECTORY_TEST/space repo"
mkdir -p "$DIRECTORY_SPACE_REPO/scripts" "$DIRECTORY_SPACE_REPO/tests"
cp "$REPOSITORY_ROOT/scripts/tests-run.sh" "$DIRECTORY_SPACE_REPO/scripts/tests-run.sh"
cat > "$DIRECTORY_SPACE_REPO/tests/01-pass.sh" <<'EOF'
#!/bin/sh
set -eu
echo '01-pass: ok'
EOF
sh "$DIRECTORY_SPACE_REPO/scripts/tests-run.sh" > "$DIRECTORY_TEST/run.out" 2>&1 \
    || fail 'the test runner failed for a path with spaces'
grep -q 'PASS 01-pass.sh' "$DIRECTORY_TEST/run.out" \
    || fail 'the test with a spaced repository path did not pass'
grep -q 'tests-run: all tests passed' "$DIRECTORY_TEST/run.out" \
    || fail 'the test runner did not report success'

test_output_cleanup "$DIRECTORY_TEST"
echo '08-tests-run: ok'
exit 0
