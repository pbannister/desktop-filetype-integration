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
    printf '%s' "$output" | grep -q 'chooser name row ok' \
        || fail "the name row check failed for $1: $output"
    printf '%s' "$output" | grep -q 'chooser view refresh ok' \
        || fail "the view refresh check failed for $1: $output"
    printf '%s' "$output" | grep -q 'chooser ui ok' \
        || fail "the chooser UI check failed for $1: $output"
}

run_chooser "$FIXTURES/sample.pdf"
printf '%s' "$output" | grep -q 'chooser action: Add notes or highlights (2)' \
    || fail "the PDF chooser did not compare annotation tools: $output"
printf '%s' "$output" | grep -q 'chooser action: Make scanned pages searchable (1)' \
    || fail 'the PDF chooser did not offer OCR'
printf '%s' "$output" | grep -q 'chooser task search ok' \
    || fail "the chooser task search check failed: $output"
printf '%s' "$output" | grep -q 'chooser evidence ok' \
    || fail "the chooser evidence check failed: $output"
run_chooser "$FIXTURES/sample.png"
if printf '%s' "$output" | grep -q 'chooser action:'; then
    fail 'the PDF actions appeared for a PNG'
fi
if printf '%s' "$output" | grep -q 'chooser task search'; then
    fail 'the task search appeared for a format without recorded actions'
fi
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

# A fake flatpak exercises the real install worker, output updates, view
# refresh, and focus through the install dialog finish path.
DIRECTORY_SELF_BIN="$DIRECTORY_TEST/self-install-bin"
mkdir -p "$DIRECTORY_SELF_BIN"
cat > "$DIRECTORY_SELF_BIN/flatpak" <<'SH'
#!/bin/sh
case "$1" in
    remote-add)
        exit 0
        ;;
    install)
        mkdir -p "$XDG_DATA_HOME/flatpak/exports/share/applications"
        cat > "$XDG_DATA_HOME/flatpak/exports/share/applications/md.example.SelfTest.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=Self Test Flatpak
Exec=/bin/true %f
X-Flatpak=md.example.SelfTest
MimeType=image/png;
DESKTOP
        printf 'Installing 1/2...\rInstalling 2/2...\nInstallation complete.\n'
        exit 0
        ;;
    *)
        exit 1
        ;;
esac
SH
chmod 755 "$DIRECTORY_SELF_BIN/flatpak"
output=$(PATH="$DIRECTORY_SELF_BIN:$PATH" FILETYPE_SELF_TEST_INSTALL=1 \
    xvfb-run -a env GDK_BACKEND=x11 "$FILETYPE" choose --self-test "$FIXTURES/sample.png" 2>&1) \
    || fail "the chooser install worker test failed: $output"
printf '%s' "$output" | grep -q 'chooser install worker ok' \
    || fail "the chooser install worker did not finish correctly: $output"
printf '%s' "$output" | grep -q 'chooser install failure ok' \
    || fail "the chooser install failure path did not report correctly: $output"
printf '%s' "$output" | grep -q 'chooser install spawn failure ok' \
    || fail "the chooser install spawn failure path did not report correctly: $output"

# A missing flatpak is provisioned by a fake package manager before the
# remote-add and install steps run. The fake pkexec fails, so the worker
# falls back to sudo -n.
rm -rf "$XDG_DATA_HOME/flatpak"
DIRECTORY_PROVIDER_BIN="$DIRECTORY_TEST/provider-bin"
DIRECTORY_PROVIDER_FLATPAK="$DIRECTORY_TEST/provider-flatpak-bin"
FILE_FLATPAK_TEMPLATE="$DIRECTORY_TEST/fake-flatpak-template.sh"
FILE_PROVIDER_LOG="$DIRECTORY_TEST/provider-calls.log"
mkdir -p "$DIRECTORY_PROVIDER_BIN" "$DIRECTORY_PROVIDER_FLATPAK"
cp "$DIRECTORY_SELF_BIN/flatpak" "$FILE_FLATPAK_TEMPLATE"
: > "$FILE_PROVIDER_LOG"
for tool_name in cp chmod mkdir cat; do
    ln -s "$(command -v "$tool_name")" "$DIRECTORY_PROVIDER_BIN/$tool_name"
done
cat > "$DIRECTORY_PROVIDER_BIN/pkexec" <<'SH'
#!/bin/sh
echo pkexec >> "$FAKE_PROVIDER_LOG"
exit 1
SH
cat > "$DIRECTORY_PROVIDER_BIN/sudo" <<'SH'
#!/bin/sh
echo sudo >> "$FAKE_PROVIDER_LOG"
shift
exec "$@"
SH
cat > "$DIRECTORY_PROVIDER_BIN/apt-get" <<'SH'
#!/bin/sh
echo apt-get >> "$FAKE_PROVIDER_LOG"
exit 1
SH
cat > "$DIRECTORY_PROVIDER_BIN/dnf" <<'SH'
#!/bin/sh
echo dnf >> "$FAKE_PROVIDER_LOG"
cp "$FAKE_FLATPAK_TEMPLATE" "$FAKE_FLATPAK_BIN/flatpak"
chmod 755 "$FAKE_FLATPAK_BIN/flatpak"
exit 0
SH
chmod 755 "$DIRECTORY_PROVIDER_BIN/pkexec" "$DIRECTORY_PROVIDER_BIN/sudo" \
    "$DIRECTORY_PROVIDER_BIN/apt-get" "$DIRECTORY_PROVIDER_BIN/dnf"
output=$(xvfb-run -a env GDK_BACKEND=x11 FILETYPE_SELF_TEST_INSTALL=1 \
    FAKE_FLATPAK_TEMPLATE="$FILE_FLATPAK_TEMPLATE" \
    FAKE_FLATPAK_BIN="$DIRECTORY_PROVIDER_FLATPAK" \
    FAKE_PROVIDER_LOG="$FILE_PROVIDER_LOG" \
    /bin/sh -c 'PATH="$1:$2" exec "$3" choose --self-test "$4"' sh \
    "$DIRECTORY_PROVIDER_BIN" "$DIRECTORY_PROVIDER_FLATPAK" \
    "$FILETYPE" "$FIXTURES/sample.png" 2>&1) \
    || fail "the chooser provider install test failed: $output"
printf '%s' "$output" | grep -q 'chooser install worker ok' \
    || fail "the provider install worker did not finish correctly: $output"
printf '%s' "$output" | grep -q 'chooser install failure ok' \
    || fail "the provider install failure path did not report correctly: $output"
printf '%s' "$output" | grep -q 'chooser install spawn failure ok' \
    || fail "the provider install spawn failure path did not report correctly: $output"
printf '%s' "$output" | grep -q 'chooser install closed ok' \
    || fail "an install did not finish after its dialog closed: $output"
printf '%s' "$output" | grep -q 'chooser about closed ok' \
    || fail "an About page did not keep its widgets until its checks finished: $output"
if printf '%s' "$output" | grep -q 'CRITICAL'; then
    fail "the chooser used a widget that no longer exists: $output"
fi
[ -x "$DIRECTORY_PROVIDER_FLATPAK/flatpak" ] \
    || fail 'the fake package manager did not install flatpak'
[ -f "$XDG_DATA_HOME/flatpak/exports/share/applications/md.example.SelfTest.desktop" ] \
    || fail 'the provider install path did not create the desktop entry'
grep -qx 'pkexec' "$FILE_PROVIDER_LOG" \
    || fail 'pkexec was not tried before the fallback'
[ "$(grep -c '^pkexec$' "$FILE_PROVIDER_LOG")" -eq 1 ] \
    || fail 'pkexec was retried after its first failure'
grep -qx 'sudo' "$FILE_PROVIDER_LOG" \
    || fail 'sudo was not tried as the pkexec fallback'
grep -qx 'apt-get' "$FILE_PROVIDER_LOG" \
    || fail 'apt-get was not tried first'
grep -qx 'dnf' "$FILE_PROVIDER_LOG" \
    || fail 'dnf was not tried after apt-get failed'

echo '80-gtk-chooser: ok'
exit 0
