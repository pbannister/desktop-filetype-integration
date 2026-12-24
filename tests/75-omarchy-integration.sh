#!/bin/sh
#
# Test the Omarchy Folio plugin: manifest, details output, and installation.
#
# Tier: portable (jq and the staged program).
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/filetype_env.sh"
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
skip_unless_tool jq

filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM

fail() {
    echo "75-omarchy-integration: $1" >&2
    exit 1
}

check_plugin_modes() { # <plugin-directory>
    if find "$1" \( -perm -002 -o -perm -020 \) -print | grep -q .; then
        fail "the Folio plugin at $1 is writable by group or others"
    fi
}

PLUGIN_SOURCE="$REPOSITORY_ROOT/sources/data/folio"
PLUGIN_STAGED="$REPOSITORY_ROOT/dataflow.out/build/program/share/folio/plugins/filetype"

[ -f "$PLUGIN_SOURCE/manifest.json" ] || fail 'the Folio manifest source is missing'
[ -f "$PLUGIN_STAGED/manifest.json" ] || fail 'the Folio manifest was not staged'
[ -x "$PLUGIN_STAGED/details" ] || fail 'the Folio details command is not executable'
check_plugin_modes "$PLUGIN_STAGED"

jq -e '
    .folio == 1 and
    .requires == ["filetype", "jq"] and
    (.actions | length) == 1 and
    .actions[0].id == "choose" and
    .actions[0].label == "Choose Application…" and
    .actions[0].files == true and
    .actions[0].single == true and
    .actions[0].detach == true and
    .actions[0].command == ["filetype", "choose"] and
    .details.command == ["./details"]
' "$PLUGIN_STAGED/manifest.json" >/dev/null || fail 'the Folio manifest is wrong'
jq -e '.["Choose Application…"] == "Choose Application…" and has("Type") and has("Recommended")' \
    "$PLUGIN_STAGED/i18n/en.json" >/dev/null || fail 'the Folio translations are wrong'

PATH="$REPOSITORY_ROOT/dataflow.out/build/program/bin:$PATH"
export PATH
"$PLUGIN_STAGED/details" "$FIXTURES/sample.png" > "$DIRECTORY_TEST/details.json" \
    || fail 'the Folio details command failed'
jq -e 'type == "array" and
       any(.[]; .[0] == "Type" and (.[1] | contains("image/png"))) and
       any(.[]; .[0] == "Category") and
       any(.[]; .[0] == "Confidence") and
       any(.[]; .[0] == "Recommended")' \
    "$DIRECTORY_TEST/details.json" >/dev/null || fail 'the Folio details output is wrong'
"$PLUGIN_STAGED/details" "$DIRECTORY_TEST/missing-file" > "$DIRECTORY_TEST/missing.json" \
    || fail 'the Folio details command failed for a missing file'
[ "$(jq -c . "$DIRECTORY_TEST/missing.json")" = '[]' ] \
    || fail 'the Folio details command did not return an empty array for a missing file'

umask 002
DESTDIR="$DIRECTORY_TEST/stage" PREFIX=/usr \
    sh "$REPOSITORY_ROOT/scripts/program-install.sh" >/dev/null \
    || fail 'program-install.sh failed'
STAGE_PLUGIN="$DIRECTORY_TEST/stage/usr/share/folio/plugins/filetype"
[ -f "$STAGE_PLUGIN/manifest.json" ] || fail 'the Folio manifest was not installed'
[ -x "$STAGE_PLUGIN/details" ] || fail 'the Folio details command was not installed executable'
[ -f "$STAGE_PLUGIN/i18n/en.json" ] || fail 'the Folio translations were not installed'
check_plugin_modes "$STAGE_PLUGIN"

DIRECTORY_USER_HOME="$DIRECTORY_TEST/user-home"
DIRECTORY_USER_DATA="$DIRECTORY_TEST/user-data"
mkdir -p "$DIRECTORY_USER_HOME" "$DIRECTORY_USER_DATA"
HOME="$DIRECTORY_USER_HOME" XDG_DATA_HOME="$DIRECTORY_USER_DATA" \
    XDG_CONFIG_HOME="$DIRECTORY_TEST/user-config" \
    FILETYPE_INTEGRATION_NO_HANDLER=1 PREFIX="$DIRECTORY_USER_HOME/.local" \
    sh "$REPOSITORY_ROOT/scripts/program-install.sh" >/dev/null \
    || fail 'program-install.sh failed for the default user prefix'
USER_PLUGIN="$DIRECTORY_USER_DATA/folio/plugins/filetype"
[ -f "$USER_PLUGIN/manifest.json" ] || fail 'the Folio plugin did not honor XDG_DATA_HOME'
[ -x "$USER_PLUGIN/details" ] || fail 'the user Folio details command is not executable'
[ -f "$USER_PLUGIN/i18n/en.json" ] || fail 'the user Folio translations were not installed'
check_plugin_modes "$USER_PLUGIN"

echo '75-omarchy-integration: ok'
exit 0
