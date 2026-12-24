#!/bin/sh
#
# Test handler install, status, idempotency, uninstall, restoration, and the
# refusal paths, entirely inside the sandboxed XDG tree.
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
    echo "70-handler-install: $1" >&2
    exit 1
}

# The C++ unit test checks MimeAppsEditor, quoting, install/uninstall.
"$REPOSITORY_ROOT/dataflow.out/build/desktop-integration-test" >/dev/null

# Bulk handler operations must not invoke `gio mime` once per MIME type.
DIRECTORY_NOGIO="$DIRECTORY_TEST/no-gio-bin"
FILE_GIO_LOG="$DIRECTORY_TEST/gio-calls.txt"
mkdir -p "$DIRECTORY_NOGIO"
cat > "$DIRECTORY_NOGIO/gio" <<EOF
#!/bin/sh
echo call >> "$FILE_GIO_LOG"
exit 1
EOF
chmod 755 "$DIRECTORY_NOGIO/gio"
: > "$FILE_GIO_LOG"
PATH="$DIRECTORY_NOGIO:$PATH" FILETYPE_INTEGRATION_NO_GIO=0 \
    "$FILETYPE" handler install --dry-run --no-nautilus --json \
    > "$DIRECTORY_TEST/no-gio-dry.json" || fail 'dry-run install with gio lookup failed'
[ ! -s "$FILE_GIO_LOG" ] \
    || fail 'handler install queried gio once per MIME type'
: > "$FILE_GIO_LOG"
set +e
PATH="$DIRECTORY_NOGIO:$PATH" FILETYPE_INTEGRATION_NO_GIO=0 \
    "$FILETYPE" handler status --json >/dev/null 2>&1
set -e
[ ! -s "$FILE_GIO_LOG" ] \
    || fail 'handler status queried gio once per MIME type'

# 1. A dry run changes nothing but reports the plan.
before=$(find "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" -type f | wc -l)
"$FILETYPE" handler install --dry-run --no-nautilus --json > "$DIRECTORY_TEST/dry.json" \
    || fail 'dry-run install failed'
"$FILETYPE" handler install --dry-run --no-nautilus > "$DIRECTORY_TEST/dry.txt" \
    || fail 'text preview failed'
grep -q 'No changes were made' "$DIRECTORY_TEST/dry.txt" \
    || fail 'the preview did not confirm that nothing changed'
if grep -Eq 'Defaults set:|now opens|Right-click|Replaced a broken default' "$DIRECTORY_TEST/dry.txt"; then
    fail 'the preview described changes as complete'
fi
jq -e 'any(.result.notes[]; contains("Would replace a broken default for image/png"))' \
    "$DIRECTORY_TEST/dry.json" >/dev/null || fail 'the preview did not describe the planned replacement'
after=$(find "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" -type f | wc -l)
[ "$before" = "$after" ] || fail 'the dry run wrote files'
jq -e '.result.ok == true and .result.dry_run == true and
       .result.handler_mime_types >= 10 and .result.defaults_set >= 1' \
    "$DIRECTORY_TEST/dry.json" >/dev/null || fail 'the dry-run document is wrong'

# 2. Install for real.
"$FILETYPE" handler install --no-nautilus --json > "$DIRECTORY_TEST/install.json" \
    || fail 'install failed'
jq -e '.result.ok == true and .result.dry_run == false and .result.defaults_set >= 1 and
       .result.handler_mime_types >= 10 and (.result.desktop_entry | endswith("filetype-handler.desktop"))' \
    "$DIRECTORY_TEST/install.json" >/dev/null || fail 'the install document is wrong'
jq -e 'any(.result.notes[]; contains("Replaced a broken default for image/png"))' \
    "$DIRECTORY_TEST/install.json" >/dev/null || fail 'the install did not report the replacement'

FILE_DESKTOP="$XDG_DATA_HOME/applications/filetype-handler.desktop"
FILE_MANIFEST="$XDG_DATA_HOME/gnome-filetype-integration/handler-manifest.json"
FILE_MIMEAPPS="$XDG_CONFIG_HOME/mimeapps.list"
[ -f "$FILE_DESKTOP" ] || fail 'the desktop entry was not written'
[ -f "$FILE_MANIFEST" ] || fail 'the manifest was not written'
[ -f "$XDG_DATA_HOME/icons/hicolor/scalable/apps/filetype-chooser.svg" ] \
    || fail 'the icon was not written'
grep -q '^Name=Discover Applications…$' "$FILE_DESKTOP" || fail 'the entry has no name'
grep -q '^Exec=.* handle %f$' "$FILE_DESKTOP" || fail 'the entry does not call handle'
grep -q 'MimeType=.*text/plain' "$FILE_DESKTOP" || fail 'the entry does not list text/plain'
grep -q 'MimeType=.*application/pdf' "$FILE_DESKTOP" || fail 'the entry does not list application/pdf'
if grep -q 'MimeType=.*inode/directory' "$FILE_DESKTOP"; then
    fail 'the entry claims directories'
fi
jq -e '.schema == 1 and .previous_defaults["image/png"] == "test-broken.desktop" and
       .previous_defaults["application/pdf"] == "" and
       (.default_types | index("application/pdf")) != null and
       (.default_types | index("image/png")) != null and
       (.default_types | index("text/plain")) == null' "$FILE_MANIFEST" >/dev/null \
    || fail 'the manifest is wrong'
grep -q '^text/plain=test-editor.desktop;$' "$FILE_MIMEAPPS" || fail 'working default changed'
grep -q '^image/png=filetype-handler.desktop;$' "$FILE_MIMEAPPS" || fail 'broken default not replaced'
grep -q '^application/pdf=filetype-handler.desktop;$' "$FILE_MIMEAPPS" || fail 'pdf default not set'
grep -q '^application/x-custom-format=filetype-handler.desktop;$' "$FILE_MIMEAPPS" \
    || fail 'custom default not set'

if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$FILE_DESKTOP" >/dev/null 2>&1 \
        || fail 'desktop-file-validate rejected the handler entry'
fi

# 2.2 The chooser is an integration, not one of the installed choices.
"$FILETYPE" apps --mime application/pdf --json > "$DIRECTORY_TEST/apps-after-install.json" \
    || fail 'apps --mime failed after installing the handler'
jq -e '[(.applications.installed[]), (.applications.available[])] |
       all(.desktop_id != "filetype-handler.desktop" and .name != "Discover Applications…")' \
    "$DIRECTORY_TEST/apps-after-install.json" >/dev/null \
    || fail 'the chooser was listed as an installed application'

# 3. Status reports the installed handler and its ownership.
"$FILETYPE" handler status --json > "$DIRECTORY_TEST/status.json" \
    || fail 'status failed after install'
jq -e '.handler.installed == true and .handler.desktop_entry_present == true and
       .handler.icon_present == true and .handler.defaults_owned >= 3' \
    "$DIRECTORY_TEST/status.json" >/dev/null || fail 'the status document is wrong'

# 4. A second install is idempotent.
"$FILETYPE" handler install --no-nautilus --json > "$DIRECTORY_TEST/install2.json" \
    || fail 'the second install failed'
jq -e '.result.defaults_set == 0 and
       ([.result.notes[] | select(contains("Replaced a broken default"))] | length) == 0' \
    "$DIRECTORY_TEST/install2.json" >/dev/null || fail 'the second install changed defaults'
[ "$(grep -c '^application/pdf=filetype-handler.desktop;$' "$FILE_MIMEAPPS")" -eq 1 ] \
    || fail 'the second install duplicated a key'

# 5. A choice the user makes after installing survives uninstall.
sed -i 's/^application\/x-custom-format=filetype-handler.desktop;$/application\/x-custom-format=test-editor.desktop;/' \
    "$FILE_MIMEAPPS"
"$FILETYPE" handler uninstall --json > "$DIRECTORY_TEST/uninstall.json" \
    || fail 'uninstall failed'
jq -e '.result.ok == true and .result.restored_defaults >= 1 and
       .result.kept_user_defaults >= 1' "$DIRECTORY_TEST/uninstall.json" >/dev/null \
    || fail 'the uninstall document is wrong'
grep -q '^application/x-custom-format=test-editor.desktop;$' "$FILE_MIMEAPPS" \
    || fail 'the user choice after install was lost'
grep -q '^image/png=test-broken.desktop;$' "$FILE_MIMEAPPS" || fail 'png default not restored'
if grep -q '^application/pdf=' "$FILE_MIMEAPPS"; then fail 'pdf default was not removed'; fi
if grep -q 'filetype-handler.desktop' "$FILE_MIMEAPPS"; then fail 'chooser default remains'; fi
for path in "$FILE_DESKTOP" "$FILE_MANIFEST" \
            "$XDG_DATA_HOME/icons/hicolor/scalable/apps/filetype-chooser.svg"; do
    [ ! -e "$path" ] || fail "uninstall left $path behind"
done

# 6. A second uninstall refuses rather than guessing.
set +e
"$FILETYPE" handler uninstall > "$DIRECTORY_TEST/uninstall2.out" 2>&1
status=$?
set -e
[ "$status" -eq 3 ] || fail "the second uninstall exited $status, expected 3"
grep -q 'nothing to uninstall' "$DIRECTORY_TEST/uninstall2.out" \
    || fail 'the second uninstall did not explain the refusal'
if grep -q '^Removed Discover Applications' "$DIRECTORY_TEST/uninstall2.out"; then
    fail 'a failed uninstall claimed success'
fi

# 7. --no-defaults registers the entry but changes no association.
filetype_cleanup
filetype_sandbox
trap filetype_cleanup EXIT HUP INT TERM
"$FILETYPE" handler install --no-defaults --no-nautilus --json > "$DIRECTORY_TEST/nodefaults.json" \
    || fail 'install --no-defaults failed'
jq -e '.result.defaults_set == 0 and
       ([.result.notes[] | select(contains("Replaced a broken default"))] | length) == 0' \
    "$DIRECTORY_TEST/nodefaults.json" >/dev/null || fail '--no-defaults changed associations'
"$FILETYPE" handler install --no-defaults --no-nautilus > "$DIRECTORY_TEST/nodefaults.txt" \
    || fail 'install without defaults or Nautilus failed'
if grep -Eq 'now opens|Right-click' "$DIRECTORY_TEST/nodefaults.txt"; then
    fail 'the install described features that were disabled'
fi
if grep -q 'filetype-handler.desktop' "$XDG_CONFIG_HOME/mimeapps.list"; then
    fail '--no-defaults wrote a default'
fi
"$FILETYPE" handler uninstall >/dev/null || fail 'the --no-defaults install could not be removed'

# 8. The sandbox guard refuses an install outside the temporary directory.
set +e
env FILETYPE_INTEGRATION_REQUIRE_SANDBOX=1 HOME="$REPOSITORY_ROOT" \
    "$FILETYPE" handler install --no-nautilus --json > "$DIRECTORY_TEST/guard.json" 2>&1
status=$?
set -e
[ "$status" -ne 0 ] || fail 'the sandbox guard accepted an install outside the sandbox'
grep -q 'refuses to write outside the temporary directory' "$DIRECTORY_TEST/guard.json" \
    || fail 'the sandbox guard refusal was not reported'
set +e
env FILETYPE_INTEGRATION_REQUIRE_SANDBOX=1 HOME="$REPOSITORY_ROOT" \
    "$FILETYPE" handler install --no-nautilus > "$DIRECTORY_TEST/guard-text.out" 2>&1
status=$?
set -e
[ "$status" -ne 0 ] || fail 'the sandbox guard accepted a text-mode install outside the sandbox'
grep -q 'Could not install Discover Applications' "$DIRECTORY_TEST/guard-text.out" \
    || fail 'the failed install did not report its failure'
if grep -q '^Installed Discover Applications' "$DIRECTORY_TEST/guard-text.out"; then
    fail 'a failed install claimed success'
fi

# 9. An uninstall that fails is a failure, not a missing handler.
if [ "$(id -u)" -ne 0 ]; then
    filetype_cleanup
    filetype_sandbox
    "$FILETYPE" handler install --no-nautilus >/dev/null || fail 'install before the failure test failed'
    chmod 555 "$XDG_CONFIG_HOME"
    set +e
    "$FILETYPE" handler uninstall > "$DIRECTORY_TEST/uninstall-failed.out" 2>&1
    status=$?
    set -e
    chmod 755 "$XDG_CONFIG_HOME"
    [ "$status" -eq 1 ] || fail "a failed uninstall exited $status, expected 1"
    grep -q 'Could not write' "$DIRECTORY_TEST/uninstall-failed.out" \
        || fail 'the failed uninstall did not explain itself'
    "$FILETYPE" handler uninstall >/dev/null || fail 'the uninstall retry failed'
fi

# 10. A default that works is kept, even when the application before it is missing.
filetype_cleanup
filetype_sandbox
cat > "$XDG_CONFIG_HOME/mimeapps.list" <<'EOF'
[Default Applications]
text/plain=gone.desktop;test-editor.desktop;
application/pdf=gone.desktop;test-editor.desktop;
image/png=gone.desktop;
EOF
cat > "$XDG_CONFIG_DIRS/mimeapps.list" <<'EOF'
[Default Applications]
image/png=test-editor.desktop;
EOF
"$FILETYPE" handler install --no-nautilus --json > "$DIRECTORY_TEST/lists.json" \
    || fail 'install with application lists failed'
grep -q '^text/plain=gone.desktop;test-editor.desktop;$' "$XDG_CONFIG_HOME/mimeapps.list" \
    || fail 'a working second default was replaced'
grep -q '^application/pdf=gone.desktop;test-editor.desktop;$' "$XDG_CONFIG_HOME/mimeapps.list" \
    || fail 'a working default that does not declare the type was replaced'
grep -q '^image/png=gone.desktop;$' "$XDG_CONFIG_HOME/mimeapps.list" \
    || fail 'a working default in the system file was replaced'
"$FILETYPE" handler uninstall >/dev/null || fail 'the uninstall after the list test failed'

# 11. A damaged or missing manifest is named, and installing again repairs it.
for damage in damaged missing; do
    filetype_cleanup
    filetype_sandbox
    "$FILETYPE" handler install --no-nautilus >/dev/null || fail 'install before the damage failed'
    if [ "$damage" = damaged ]; then
        echo '{bad' > "$FILE_MANIFEST"
    else
        rm "$FILE_MANIFEST"
    fi
    set +e
    "$FILETYPE" handler status > "$DIRECTORY_TEST/damaged-status.out" 2>&1
    "$FILETYPE" handler uninstall > "$DIRECTORY_TEST/damaged.out" 2>&1
    status=$?
    set -e
    [ "$status" -ne 0 ] || fail "uninstall accepted a $damage manifest"
    grep -q "manifest.*$damage" "$DIRECTORY_TEST/damaged-status.out" \
        || fail "status did not name the $damage manifest"
    grep -q "manifest.*$damage.*handler install" "$DIRECTORY_TEST/damaged.out" \
        || fail "uninstall did not name the $damage manifest and its fix"
    "$FILETYPE" handler install --no-nautilus >/dev/null || fail "the $damage repair failed"
    jq -e '[.previous_defaults[] | select(. == "filetype-handler.desktop")] == [] and
           (.backups | length) == 0' "$FILE_MANIFEST" >/dev/null \
        || fail "the manifest repaired from $damage records the handler as the user's"
    "$FILETYPE" handler uninstall >/dev/null || fail "uninstall after the $damage repair failed"
    if grep -q 'filetype-handler.desktop' "$FILE_MIMEAPPS"; then
        fail "a default still names the removed handler after the $damage repair"
    fi
    [ ! -e "$FILE_DESKTOP" ] || fail "the handler entry remains after the $damage repair"
done

# 12. Uninstall restores the user's entries exactly, and copies in no system default.
filetype_cleanup
filetype_sandbox
cat > "$FILE_MIMEAPPS" <<'EOF'
[Default Applications]
image/png=gone-one.desktop;gone-two.desktop;
EOF
cp "$FILE_MIMEAPPS" "$DIRECTORY_TEST/before.list"
cat > "$XDG_CONFIG_DIRS/mimeapps.list" <<'EOF'
[Default Applications]
application/pdf=gone-system.desktop;
EOF
"$FILETYPE" handler install --no-nautilus >/dev/null || fail 'install before the restore test failed'
grep -q '^application/pdf=filetype-handler.desktop;$' "$FILE_MIMEAPPS" \
    || fail 'the broken system default was not replaced'
"$FILETYPE" handler install --no-nautilus >/dev/null || fail 'the refresh before the restore test failed'
"$FILETYPE" handler uninstall >/dev/null || fail 'uninstall in the restore test failed'
cmp -s "$DIRECTORY_TEST/before.list" "$FILE_MIMEAPPS" \
    || fail "uninstall did not restore the user's file: $(cat "$FILE_MIMEAPPS")"

echo '70-handler-install: ok'
exit 0
