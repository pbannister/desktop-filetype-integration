#!/bin/sh
#
# project_helpers.sh: project-owned helpers for the tests in tests/ and
# common.in/tests/.
#
# Sourced by common.in/tests/lib/test_helpers.sh when present; never executed.
#
# Working files for a test go under tests.out/, never under /tmp, and each test
# owns exactly one subdirectory of it, named after the test. See
# common.in/prompts/01-contract.md section 7.

test_output_directory() {
    if [ -n "${PROJECT_ROOT:-}" ]; then
        directory_repository=$PROJECT_ROOT
    else
        directory_caller=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
        if [ "$(basename -- "$(dirname -- "$directory_caller")")" = 'common.in' ]; then
            directory_repository=$(CDPATH= cd -- "$directory_caller/../.." && pwd)
        else
            directory_repository=$(CDPATH= cd -- "$directory_caller/.." && pwd)
        fi
    fi
    name_test=$(basename -- "$0" .sh)
    directory_test="$directory_repository/tests.out/$name_test"
    rm -rf "$directory_test"
    mkdir -p "$directory_test"
    printf '%s\n' "$directory_test"
}

test_output_cleanup() {
    rm -rf "$1"
}
