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

"$REPOSITORY_ROOT/dataflow.out/build/mime-index-test"

echo '20-mime-index: ok'
exit 0
