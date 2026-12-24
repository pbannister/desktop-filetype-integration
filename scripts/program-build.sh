#!/bin/sh
#
# program-build.sh: configure and build the C++ implementation and stage it
# under dataflow.out/build/program, the layout program-install.sh and the
# release packager expect.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
DIRECTORY_SOURCE="$REPOSITORY_ROOT/sources"
DIRECTORY_BUILD="$REPOSITORY_ROOT/dataflow.out/build"
DIRECTORY_PROGRAM="$DIRECTORY_BUILD/program"
BUILD_TYPE=${BUILD_TYPE:-Release}

mkdir -p "$DIRECTORY_BUILD" "$DIRECTORY_PROGRAM/bin" "$DIRECTORY_PROGRAM/lib/gnome-filetype-integration"
sh "$DIRECTORY_SCRIPT/version-generate.sh"
cmake -S "$DIRECTORY_SOURCE" -B "$DIRECTORY_BUILD" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
cmake --build "$DIRECTORY_BUILD" --parallel

rm -rf "$DIRECTORY_PROGRAM"
mkdir -p "$DIRECTORY_PROGRAM/bin" "$DIRECTORY_PROGRAM/lib/gnome-filetype-integration"
cp "$DIRECTORY_BUILD/filetype" "$DIRECTORY_PROGRAM/bin/filetype"
chmod 755 "$DIRECTORY_PROGRAM/bin/filetype"
if [ -f "$DIRECTORY_BUILD/filetype-nautilus.so" ]; then
    cp "$DIRECTORY_BUILD/filetype-nautilus.so" "$DIRECTORY_PROGRAM/lib/gnome-filetype-integration/filetype-nautilus.so"
    cp "$DIRECTORY_BUILD/filetype-nautilus.so" "$DIRECTORY_PROGRAM/bin/filetype-nautilus.so"
    chmod 755 "$DIRECTORY_PROGRAM/bin/filetype-nautilus.so"
fi
cp "$DIRECTORY_SOURCE/data/filetype-chooser.svg" "$DIRECTORY_PROGRAM/bin/filetype-chooser.svg"
chmod 644 "$DIRECTORY_PROGRAM/bin/filetype-chooser.svg"
DIRECTORY_FOLIO_PLUGIN="$DIRECTORY_PROGRAM/share/folio/plugins/filetype"
(umask 022 && mkdir -p "$DIRECTORY_FOLIO_PLUGIN")
cp -R "$DIRECTORY_SOURCE/data/folio/." "$DIRECTORY_FOLIO_PLUGIN/"
chmod -R go-w "$DIRECTORY_FOLIO_PLUGIN"
chmod 755 "$DIRECTORY_FOLIO_PLUGIN/details"

"$DIRECTORY_PROGRAM/bin/filetype" catalog-export --fail-on-missing \
    > "$REPOSITORY_ROOT/dataflow.out/catalog-stats.json"
echo "program-build: catalog report: $REPOSITORY_ROOT/dataflow.out/catalog-stats.json"
cat "$REPOSITORY_ROOT/dataflow.out/catalog-stats.json" | sed -n 's/^  "\(types\|extensions\|unhandled_types\)": \([0-9]*\).*/program-build: \1: \2/p' || true
echo "program-build: staged $DIRECTORY_PROGRAM"
