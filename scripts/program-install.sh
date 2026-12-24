#!/bin/sh
#
# program-install.sh: install the built C++ program under PREFIX.
#
# Environment:
#   PREFIX                          install root (default: $HOME/.local)
#   DESTDIR                         staging root for packaging
#   FILETYPE_INTEGRATION_NO_HANDLER set to 1 to install the tools without
#                                   registering the desktop handler
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
PREFIX=${PREFIX:-$HOME/.local}
DESTDIR=${DESTDIR:-}
DIRECTORY_PROGRAM="$REPOSITORY_ROOT/dataflow.out/build/program"

if [ ! -x "$DIRECTORY_PROGRAM/bin/filetype" ]; then
    echo "program-install: the program is not built; run scripts/program-build.sh first" >&2
    exit 1
fi

DIRECTORY_BIN="$DESTDIR$PREFIX/bin"
DIRECTORY_LIB="$DESTDIR$PREFIX/lib/gnome-filetype-integration"
DIRECTORY_ICON="$DESTDIR$PREFIX/share/icons/hicolor/scalable/apps"
DIRECTORY_FOLIO_PLUGIN="$DESTDIR$PREFIX/share/folio/plugins/filetype"
if [ -z "$DESTDIR" ] && [ "$PREFIX" = "$HOME/.local" ]; then
    DIRECTORY_FOLIO_PLUGIN="${XDG_DATA_HOME:-$HOME/.local/share}/folio/plugins/filetype"
fi

mkdir -p "$DIRECTORY_BIN" "$DIRECTORY_LIB" "$DIRECTORY_ICON"
cp "$DIRECTORY_PROGRAM/bin/filetype" "$DIRECTORY_BIN/filetype"
chmod 755 "$DIRECTORY_BIN/filetype"
if [ -f "$DIRECTORY_PROGRAM/lib/gnome-filetype-integration/filetype-nautilus.so" ]; then
    cp "$DIRECTORY_PROGRAM/lib/gnome-filetype-integration/filetype-nautilus.so" \
       "$DIRECTORY_LIB/filetype-nautilus.so"
    cp "$DIRECTORY_PROGRAM/lib/gnome-filetype-integration/filetype-nautilus.so" \
       "$DIRECTORY_BIN/filetype-nautilus.so"
fi
if [ -f "$DIRECTORY_PROGRAM/bin/filetype-chooser.svg" ]; then
    cp "$DIRECTORY_PROGRAM/bin/filetype-chooser.svg" "$DIRECTORY_BIN/filetype-chooser.svg"
    cp "$DIRECTORY_PROGRAM/bin/filetype-chooser.svg" "$DIRECTORY_ICON/filetype-chooser.svg"
else
    cp "$REPOSITORY_ROOT/sources/data/filetype-chooser.svg" "$DIRECTORY_ICON/filetype-chooser.svg" 2>/dev/null || true
fi
if [ -d "$DIRECTORY_PROGRAM/share/folio/plugins/filetype" ]; then
    (umask 022 && mkdir -p "$DIRECTORY_FOLIO_PLUGIN")
    cp -R "$DIRECTORY_PROGRAM/share/folio/plugins/filetype/." "$DIRECTORY_FOLIO_PLUGIN/"
    chmod -R go-w "$DIRECTORY_FOLIO_PLUGIN"
    chmod 755 "$DIRECTORY_FOLIO_PLUGIN/details"
fi
echo "program-install: installed filetype into $DIRECTORY_BIN"

if [ -n "$DESTDIR" ]; then
    echo "program-install: DESTDIR is set; the desktop handler was not registered"
    echo "program-install: run '$PREFIX/bin/filetype handler install' after unpacking on the target host"
    exit 0
fi

if [ "${FILETYPE_INTEGRATION_NO_HANDLER:-0}" = 1 ]; then
    echo "program-install: FILETYPE_INTEGRATION_NO_HANDLER=1; the desktop handler was not registered"
    echo "program-install: run '$PREFIX/bin/filetype handler install' when you want it"
    exit 0
fi

FILETYPE_EXECUTABLE="$PREFIX/bin/filetype" "$PREFIX/bin/filetype" handler install
echo "program-install: registered the Discover Applications…"
