#!/bin/sh
#
# Test that the GTK4 chooser builds its window under a virtual X server.
#
# Tier: tool-gated (xvfb-run and GTK4).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool xvfb-run

if ! pkg-config --exists gtk4 2>/dev/null; then
    echo 'SKIP: missing tool: gtk4'
    exit 0
fi

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM
MESA_SHADER_CACHE_DISABLE=true
MESA_GLSL_CACHE_DISABLE=true
export MESA_SHADER_CACHE_DISABLE MESA_GLSL_CACHE_DISABLE

fail() {
    echo "80-gtk-chooser: $1" >&2
    exit 1
}

run_chooser() {
    output=$(xvfb-run -a env GDK_BACKEND=x11 "$FILETYPE" choose --self-test "$1" 2>&1) \
        || fail "the chooser failed for $1: $output"
    printf '%s' "$output" | grep -q 'chooser window built' \
        || fail "the chooser window was not built for $1"
    printf '%s' "$output" | grep -q 'chooser output scroll ok' \
        || fail "the install output scroll check failed for $1: $output"
    printf '%s' "$output" | grep -q 'chooser output overwrite ok' \
        || fail "the install output overwrite check failed for $1: $output"
    printf '%s' "$output" | grep -q 'chooser view refresh ok' \
        || fail "the view refresh check failed for $1: $output"
}

run_chooser "$FIXTURES/sample.png"
run_chooser "$FIXTURES/sample.custom"
run_chooser "$FIXTURES/sample-renamed.txt"
run_chooser "$FIXTURES/sample.gguf"
run_chooser "$FIXTURES/sample.pkpass"
run_chooser "$FIXTURES/Dockerfile"
run_chooser "$FIXTURES/sample-script"
run_chooser "$FIXTURES/sample-java-archive"
run_chooser "$FIXTURES/sample-appimage"

output=$(xvfb-run -a env GDK_BACKEND=x11 "$FILETYPE" handle --self-test "$FIXTURES/sample.txt" 2>&1) \
    || fail 'handle failed'
printf '%s' "$output" | grep -q 'chooser window built' || fail 'handle did not build the window'
printf '%s' "$output" | grep -q 'chooser output scroll ok' \
    || fail "handle output scroll check failed: $output"
printf '%s' "$output" | grep -q 'chooser output overwrite ok' \
    || fail "handle output overwrite check failed: $output"
printf '%s' "$output" | grep -q 'chooser view refresh ok' \
    || fail "handle view refresh check failed: $output"

# Two chooser processes must not share a GApplication instance.
FILE_ONE="$DIRECTORY_TEST/parallel-one.log"
FILE_TWO="$DIRECTORY_TEST/parallel-two.log"
xvfb-run -a -n 91 env GDK_BACKEND=x11 "$FILETYPE" choose --self-test "$FIXTURES/sample.png" \
    >"$FILE_ONE" 2>&1 &
PID_ONE=$!
xvfb-run -a -n 92 env GDK_BACKEND=x11 "$FILETYPE" choose --self-test "$FIXTURES/sample.custom" \
    >"$FILE_TWO" 2>&1 &
PID_TWO=$!
status_one=0
wait "$PID_ONE" || status_one=$?
status_two=0
wait "$PID_TWO" || status_two=$?
[ "$status_one" -eq 0 ] || fail 'the first parallel chooser failed'
[ "$status_two" -eq 0 ] || fail 'the second parallel chooser failed'
grep -q 'chooser window built' "$FILE_ONE" || fail 'the first parallel chooser built no window'
grep -q 'chooser window built' "$FILE_TWO" || fail 'the second parallel chooser built no window'

# Paths with spaces and shell metacharacters work in the window.
FILE_TRICKY="$DIRECTORY_TEST/my \$(id) 'file'.txt"
printf 'hello\n' > "$FILE_TRICKY"
run_chooser "$FILE_TRICKY"

echo '80-gtk-chooser: ok'
exit 0
