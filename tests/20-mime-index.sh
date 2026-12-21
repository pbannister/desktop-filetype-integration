#!/bin/sh
#
# Test the MIME index: globs, weights, compound extensions, aliases,
# subclasses, categories, and descriptions.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"
DIRECTORY_TEST=$(test_output_directory)
export FILETYPE_TEST_DIR="$DIRECTORY_TEST"

"$REPOSITORY_ROOT/dataflow.out/build/mime-index-test"

test_output_cleanup "$DIRECTORY_TEST"
echo '20-mime-index: ok'
exit 0
