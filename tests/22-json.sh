#!/bin/sh
#
# Test JSON parsing, serialization, and integer conversion helpers.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"

"$REPOSITORY_ROOT/dataflow.out/build/json-util-test"

echo '22-json: ok'
exit 0
