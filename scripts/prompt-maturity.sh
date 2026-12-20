#!/bin/sh
#
# prompt-maturity.sh: score the machine-checkable part of the prompt-maturity
# rubric in common.in/documents/07-prompt-maturity.md.
#
# Usage: prompt-maturity.sh [PROJECT_DIR]
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJECT_ROOT=$(CDPATH= cd -- "${1:-"$DIRECTORY_SCRIPT/.."}" && pwd)

if [ ! -d "$PROJECT_ROOT/common.in/prompts" ] \
        && [ -f "$PROJECT_ROOT/rules.lock" ] \
        && [ -f "$PROJECT_ROOT/scripts/rules-import.sh" ]; then
    sh "$PROJECT_ROOT/scripts/rules-import.sh" "$PROJECT_ROOT" --quiet
fi

has_file() {
    [ -f "$PROJECT_ROOT/$1" ]
}

has_text() {
    [ -f "$PROJECT_ROOT/$1" ] && grep -qF "$2" "$PROJECT_ROOT/$1"
}

count_files() {
    set -- "$PROJECT_ROOT"/$1
    count=0
    for candidate in "$@"; do
        [ -f "$candidate" ] && count=$((count + 1))
    done
    echo "$count"
}

score=0
max=0

report() {
    score=$((score + $2))
    max=$((max + $3))
    printf '%-32s %s/%s  %s\n' "$1" "$2" "$3" "$4"
}

report 'entry point' \
    "$(if has_text common.in/tests/09-prompt-contract.sh 'AGENTS.md is missing'; then echo 3;
        elif has_file AGENTS.md; then echo 1; else echo 0; fi)" 3 \
    'AGENTS.md, checked by the validator'

if has_file scripts/context-budget.sh && has_text common.in/prompts/02-workflow.md 'Always-loaded context budget:'; then
    score_context=3
elif has_text common.in/prompts/02-workflow.md 'mandatory baseline'; then
    score_context=2
else
    score_context=1
fi
report 'context budget' "$score_context" 3 \
    'baseline plus task-relevant load, measured against a declared budget'

if has_text common.in/tests/09-prompt-contract.sh 'RULE_FAMILIES' && has_file common.in/tests/13-corpus-coverage.sh; then
    score_authority=3
else
    score_authority=2
fi
report 'authority' "$score_authority" 3 \
    'one home per rule; duplicates rejected; coverage enforced'

if has_text common.in/prompts/01-contract.md 'A file may be modified only when the task states the operation'; then
    score_scope=3
else
    score_scope=1
fi
report 'scope and authorization' "$score_scope" 3 \
    'operation lines plus the TASK-FILES agreement check'

if has_text Makefile 'test:' && has_text Makefile 'status:'; then score_loop=3; else score_loop=1; fi
report 'feedback loop' "$score_loop" 3 \
    'make test and make status'

if has_file TODO.md && has_file common.in/records/README.md; then
    score_memory=3
else
    score_memory=1
fi
report 'durable memory' "$score_memory" 3 \
    'TODO.md and the record forms'

if has_text common.in/prompts/01-contract.md 'as untrusted input' && has_file scripts/leak-gate.sh; then
    score_safety=2
else
    score_safety=1
fi
has_eval_injection() {
    for candidate in "$PROJECT_ROOT"/common.in/evals/*.md "$PROJECT_ROOT"/evals/*.md; do
        [ -f "$candidate" ] || continue
        grep -qi 'injection' "$candidate" && return 0
    done
    return 1
}

if [ "$score_safety" = 2 ] \
    && has_text common.in/tests/09-prompt-contract.sh 'authorizes a protected path' \
    && has_eval_injection; then
    score_safety=3
fi
report 'safety' "$score_safety" 3 \
    'untrusted content, the leak gate, a protected-path deny list, and an injection case'

count_eval_shared=$(count_files 'common.in/evals/[0-9][0-9]-*.md')
count_eval_local=$(count_files 'evals/[0-9][0-9]-*.md')
count_eval=$((count_eval_shared + count_eval_local))
if [ "$count_eval" -ge 3 ]; then score_eval=2; elif [ -d "$PROJECT_ROOT/evals" ]; then score_eval=1; else score_eval=0; fi
report 'behavioral evals' "$score_eval" 3 \
    "$count_eval case(s); manual and probabilistic, not measured automatically"

if has_file common.in/tests/13-corpus-coverage.sh; then score_discipline=3; else score_discipline=1; fi
report 'prompt-change discipline' "$score_discipline" 3 \
    'every validator check has a corpus fixture'

if has_text common.in/prompts/02-workflow.md 'its own git worktree'; then score_parallel=2; else score_parallel=1; fi
if [ "$score_parallel" = 2 ] \
    && has_text common.in/prompts/capabilities/execution/08-delegation-authority.md 'Isolation is not authority' \
    && has_text common.in/tests/09-prompt-contract.sh 'delegation authority'; then
    score_parallel=3
fi
report 'parallel work' "$score_parallel" 3 \
    'worktree isolation plus the delegation-authority rule'

echo "prompt-maturity: $score/$max"
echo 'prompt-maturity: a ceiling below 3 is the finding; see common.in/documents/07-prompt-maturity.md'
exit 0
