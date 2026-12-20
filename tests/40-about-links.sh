#!/bin/sh
#
# Test the About candidate list, categories, and history.
#
# Tier: portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
. "$DIRECTORY_SCRIPT/lib/test_helpers.sh"

"$REPOSITORY_ROOT/dataflow.out/build/about-links-test"

echo '40-about-links: ok'
exit 0
