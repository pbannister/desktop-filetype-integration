#!/bin/sh
#
# Test the optional Nautilus extension build and installation.
#
# Tier: tool-gated (pkg-config and libnautilus-extension development files).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool pkg-config
if ! pkg-config --exists nautilus-extension 2>/dev/null &&
        ! pkg-config --exists libnautilus-extension-4 2>/dev/null; then
    skip_test 'missing tool: libnautilus-extension'
fi
skip_unless_tool jq

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

fail() {
    echo "74-nautilus-extension: $1" >&2
    exit 1
}

PLUGIN="$REPOSITORY_ROOT/dataflow.out/build/program/bin/filetype-nautilus.so"
[ -f "$PLUGIN" ] || fail 'the Nautilus extension was not built'
if command -v nm >/dev/null 2>&1; then
    for symbol in nautilus_module_initialize nautilus_module_shutdown nautilus_module_list_types; do
        nm -D "$PLUGIN" 2>/dev/null | grep -q " T $symbol$" \
            || fail "the Nautilus extension does not export $symbol"
    done
fi

"$FILETYPE" handler install --json > "$DIRECTORY_TEST/install.json" \
    || fail 'handler install with the Nautilus extension failed'
jq -e '.result.ok == true and
       (.result.nautilus_extension | endswith("/nautilus/extensions/filetype-nautilus.so"))' \
    "$DIRECTORY_TEST/install.json" >/dev/null \
    || fail 'handler install did not report the Nautilus extension'
PLUGIN_INSTALLED="$XDG_DATA_HOME/nautilus/extensions/filetype-nautilus.so"
[ -x "$PLUGIN_INSTALLED" ] || fail 'the Nautilus extension was not installed executable'
"$FILETYPE" handler status --json > "$DIRECTORY_TEST/status.json" \
    || fail 'handler status failed with the Nautilus extension'
jq -e '.handler.nautilus_available == true and .handler.nautilus_installed == true' \
    "$DIRECTORY_TEST/status.json" >/dev/null \
    || fail 'handler status did not report the installed Nautilus extension'
"$FILETYPE" handler uninstall --json > "$DIRECTORY_TEST/uninstall.json" \
    || fail 'handler uninstall failed with the Nautilus extension'
[ ! -e "$PLUGIN_INSTALLED" ] || fail 'handler uninstall left the Nautilus extension behind'

echo '74-nautilus-extension: ok'
exit 0
