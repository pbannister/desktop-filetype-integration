#!/bin/sh
#
# Test desktop application discovery and MIME default resolution against a
# synthetic fixture desktop.  No real desktop is read.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"

"$REPOSITORY_ROOT/dataflow.out/build/desktop-application-test"

echo '25-desktop-application: ok'
exit 0
