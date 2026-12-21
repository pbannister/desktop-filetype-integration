#!/bin/sh
#
# Test the process helpers: detached child reaping and command output capture.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
DIRECTORY_TEST=$(test_output_directory)
export FILETYPE_TEST_DIR="$DIRECTORY_TEST"

"$REPOSITORY_ROOT/dataflow.out/build/process-test"

test_output_cleanup "$DIRECTORY_TEST"
echo '18-process: ok'
exit 0
