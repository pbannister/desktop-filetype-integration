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
DIRECTORY_TEST=$(test_output_directory)
export FILETYPE_TEST_DIR="$DIRECTORY_TEST"

"$REPOSITORY_ROOT/dataflow.out/build/desktop-application-test"

test_output_cleanup "$DIRECTORY_TEST"
echo '25-desktop-application: ok'
exit 0
