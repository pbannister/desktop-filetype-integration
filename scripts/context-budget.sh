#!/bin/sh
#
# context-budget.sh: measure the always-loaded context and enforce the budget.
#
# The always-loaded context is the entry point, the mandatory common baseline
# that common.in/prompts/02-workflow.md section 1 lists, and the project's local
# rule files (prompts/[12][0-9]-*.md), which apply to every task.
# The baseline section declares the default budget; a project may state its own
# limit in prompts/10-project.md, because the local rules are the part that
# varies by project.
#
# Read-only when common.in/ is present; imports common.in/ first if rules.lock
# exists and common.in/ is not yet populated. Never blocks on standard input
# (common.in/prompts/03-conventions.md section 7.1).
#
# Usage: context-budget.sh [PROJECT_DIR]
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJECT_ROOT=$(CDPATH= cd -- "${1:-"$DIRECTORY_SCRIPT/.."}" && pwd)

if [ ! -f "$PROJECT_ROOT/common.in/prompts/02-workflow.md" ] \
        && [ -f "$PROJECT_ROOT/rules.lock" ] \
        && [ -f "$PROJECT_ROOT/scripts/rules-import.sh" ]; then
    sh "$PROJECT_ROOT/scripts/rules-import.sh" "$PROJECT_ROOT" --quiet
fi

if [ -f "$PROJECT_ROOT/common.in/prompts/02-workflow.md" ]; then
    FILE_WORKFLOW="$PROJECT_ROOT/common.in/prompts/02-workflow.md"
else
    FILE_WORKFLOW="$PROJECT_ROOT/prompts/02-workflow.md"
fi

if [ ! -f "$FILE_WORKFLOW" ]; then
    echo "context-budget: missing common.in/prompts/02-workflow.md under: $PROJECT_ROOT" >&2
    exit 2
fi

read_budget() {
    sed -n 's/^Always-loaded context budget:[[:space:]]*\([0-9][0-9]*\) bytes.*$/\1/p' "$1" \
        | head -n 1
}

budget=$(read_budget "$FILE_WORKFLOW")
if [ -z "$budget" ]; then
    echo 'context-budget: 02-workflow.md declares no "Always-loaded context budget: <N> bytes" line' >&2
    exit 2
fi
budget_source='common.in/prompts/02-workflow.md'

# A project may state its own limit; the local rules are the part that varies.
FILE_LOCAL_RULES="$PROJECT_ROOT/prompts/10-project.md"
if [ -f "$FILE_LOCAL_RULES" ]; then
    budget_local=$(read_budget "$FILE_LOCAL_RULES")
    if [ -n "$budget_local" ]; then
        budget=$budget_local
        budget_source='prompts/10-project.md'
    fi
fi

# Normalize a zero-padded declaration, so a fixed-width number is not read as octal.
budget=$(printf '%s' "$budget" | sed 's/^0*//')
budget=${budget:-0}

files=$(sed -n '/^Always load the mandatory baseline/,/^After the baseline/p' "$FILE_WORKFLOW" \
    | sed -n 's/^- `\(\(common\.in\/\)\{0,1\}prompts\/[^`]*\)`$/\1/p')
if [ -z "$files" ]; then
    echo 'context-budget: section 1 lists no baseline files' >&2
    exit 2
fi

total=0
count=0
count_local=0
largest_name='none'
largest_size=0

add_file() {
    rel=$1
    size=$(wc -c < "$PROJECT_ROOT/$rel" | tr -d ' ')
    total=$((total + size))
    if [ "$size" -gt "$largest_size" ]; then
        largest_size=$size
        largest_name=$rel
    fi
    printf '  %7d  %s\n' "$size" "$rel"
}

for rel in $files; do
    if [ ! -f "$PROJECT_ROOT/$rel" ]; then
        echo "context-budget: baseline file is missing: $rel" >&2
        exit 2
    fi
    add_file "$rel"
    count=$((count + 1))
done

# The project's local rule files apply to every task, so they are always-loaded.
for file_local in "$PROJECT_ROOT"/prompts/[12][0-9]-*.md; do
    [ -f "$file_local" ] || continue
    rel_local=${file_local#"$PROJECT_ROOT"/}
    add_file "$rel_local"
    count_local=$((count_local + 1))
done

# The entry point is always loaded when the project has one.
if [ -f "$PROJECT_ROOT/AGENTS.md" ]; then
    add_file 'AGENTS.md'
fi

if [ "$total" -gt "$budget" ]; then
    echo "context-budget: $total bytes exceeds the declared budget of $budget bytes ($budget_source)" >&2
    echo "context-budget: the largest contributor is $largest_name at $largest_size bytes" >&2
    echo 'context-budget: move a conditional rule out of the baseline or the local rules, or raise the budget deliberately' >&2
    exit 1
fi

printf 'context-budget: ok (%s/%s bytes, %s baseline files, %s local rule files, plus the entry point)\n' \
    "$total" "$budget" "$count" "$count_local"
exit 0
