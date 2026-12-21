#!/bin/sh
#
# filetype_env.sh: a sandboxed desktop for the file type tests.
#
# Source this file, then call filetype_sandbox.  It creates a temporary HOME,
# XDG data/config/cache directories, and an XDG_DATA_DIRS tree holding the
# fixture MIME database and fixture desktop entries.  No test reads or writes
# the real desktop.

filetype_sandbox() {
    name_test=$(basename -- "$0" .sh)
    DIRECTORY_TEST="$REPOSITORY_ROOT/tests.out/$name_test"
    rm -rf "$DIRECTORY_TEST"
    mkdir -p "$DIRECTORY_TEST/home" "$DIRECTORY_TEST/data" "$DIRECTORY_TEST/config" \
             "$DIRECTORY_TEST/cache" "$DIRECTORY_TEST/xdg" "$DIRECTORY_TEST/xdgconfig"
    cp -R "$REPOSITORY_ROOT/dataflow.in/mime/." "$DIRECTORY_TEST/xdg/mime/"
    cp -R "$REPOSITORY_ROOT/dataflow.in/applications/." "$DIRECTORY_TEST/xdg/applications/"
    mkdir -p "$DIRECTORY_TEST/xdg/metainfo"
    cp -R "$REPOSITORY_ROOT/dataflow.in/metainfo/." "$DIRECTORY_TEST/xdg/metainfo/"
    cp "$REPOSITORY_ROOT/dataflow.in/mimeapps.list" "$DIRECTORY_TEST/config/mimeapps.list"

    HOME="$DIRECTORY_TEST/home"
    XDG_DATA_HOME="$DIRECTORY_TEST/data"
    XDG_CONFIG_HOME="$DIRECTORY_TEST/config"
    XDG_CACHE_HOME="$DIRECTORY_TEST/cache"
    XDG_CONFIG_DIRS="$DIRECTORY_TEST/xdgconfig"
    XDG_DATA_DIRS="$DIRECTORY_TEST/xdg"
    XDG_CURRENT_DESKTOP=
    TMPDIR="$DIRECTORY_TEST"
    FILETYPE_MIME_TYPES_FILE="$DIRECTORY_TEST/xdg/mime/mime.types"
    FILETYPE_INTEGRATION_NO_GIO=1
    FILETYPE_EXECUTABLE="$REPOSITORY_ROOT/dataflow.out/build/program/bin/filetype"
    FILETYPE_INTEGRATION_REQUIRE_SANDBOX=1
    FILETYPE_TEST_DIR="$DIRECTORY_TEST"
    export HOME XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME XDG_CONFIG_DIRS \
           XDG_DATA_DIRS XDG_CURRENT_DESKTOP TMPDIR FILETYPE_MIME_TYPES_FILE \
           FILETYPE_INTEGRATION_NO_GIO FILETYPE_EXECUTABLE \
           FILETYPE_INTEGRATION_REQUIRE_SANDBOX FILETYPE_TEST_DIR

    case "$HOME:$XDG_DATA_HOME:$XDG_CONFIG_HOME" in
        "$DIRECTORY_TEST"/*:"$DIRECTORY_TEST"/*:"$DIRECTORY_TEST"/*) ;;
        *)
            echo "filetype_env: refusing to run outside the sandbox: $HOME" >&2
            exit 1
            ;;
    esac

    FILETYPE="$REPOSITORY_ROOT/dataflow.out/build/program/bin/filetype"
    if [ ! -x "$FILETYPE" ]; then
        sh "$REPOSITORY_ROOT/scripts/program-build.sh" >/dev/null
    fi
    FIXTURES="$REPOSITORY_ROOT/dataflow.in/fixtures"
    FILETYPE_FIXTURES="$FIXTURES"
    export FILETYPE_FIXTURES
}

filetype_cleanup() {
    status_cleanup=$?
    if [ -n "${DIRECTORY_TEST:-}" ] && [ -d "$DIRECTORY_TEST" ] &&
            [ "$status_cleanup" -eq 0 ]; then
        rm -rf "$DIRECTORY_TEST"
    fi
}
