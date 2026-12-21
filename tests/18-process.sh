#!/bin/sh
#
# Test the process helpers: detached child reaping and command output capture.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"

"$REPOSITORY_ROOT/dataflow.out/build/process-test"

echo '18-process: ok'
exit 0
