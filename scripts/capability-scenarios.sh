#!/bin/sh
# Run the recorded capability recommendation scenarios and report suitability,
# coverage and explanation results. Read-only and portable.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
FILE_BINARY=${FILETYPE_EXECUTABLE:-"$REPOSITORY_ROOT/dataflow.out/build/program/bin/filetype"}
FILE_SCENARIOS=${FILETYPE_CAPABILITY_SCENARIOS:-"$REPOSITORY_ROOT/dataflow.in/capability-scenarios.json"}
FILE_OUTPUT=${1:-}

if [ ! -x "$FILE_BINARY" ]; then
    echo "capability-scenarios: the filetype binary is not built; run make build" >&2
    exit 1
fi

total=$(jq '.scenarios | length' "$FILE_SCENARIOS")
suitable_first=0
suitable_top3=0
unsuitable_above=0
unmet=0
missing_explanation=0
scenarios_json='[]'
i=0
while [ "$i" -lt "$total" ]; do
    scenario=$(jq ".scenarios[$i]" "$FILE_SCENARIOS")
    id=$(printf '%s' "$scenario" | jq -r '.id')
    mime=$(printf '%s' "$scenario" | jq -r '.mime')
    action=$(printf '%s' "$scenario" | jq -r '.action')
    expected=$(printf '%s' "$scenario" | jq -c '.expected_suitable')
    expected_empty=$(printf '%s' "$scenario" | jq -r '.expected_empty_actions')
    if [ "$expected_empty" = true ]; then
        result=$(jq -n --arg id "$id" --argjson expected "$expected" '{
            id:$id, applicable:true, tools:[], suitable_first:true,
            suitable_top3:true, unsuitable_above_suitable:0, unmet:false,
            explanation:"No catalog action is recorded for this format; ordinary applications remain available."
        }')
    else
        output=$("$FILE_BINARY" apps --action "$action" --mime "$mime" --json)
        result=$(printf '%s' "$output" | jq -c --arg id "$id" --argjson expected "$expected" '
            .actions[0].tools as $tools
            | ($tools | map(.id)) as $ids
            | ([ $expected[] | select(. as $e | $ids | index($e)) ] | length) as $suitable
            | (if ($ids | length) > 0 then ($ids[0:1] | map(. as $x | select($expected | index($x) | not)) | length) else 0 end) as $bad
            | {
                id:$id,
                applicable:true,
                tools:$tools,
                suitable_first: (($ids | length) > 0 and ($expected | index($ids[0]) != null)),
                suitable_top3: (($ids[0:3] | map(. as $x | select($expected | index($x) != null)) | length) > 0),
                unsuitable_above_suitable: ([range(0; $ids|length) as $i | select($expected | index($ids[$i]) != null) | $i][0] // 0),
                unmet: ($suitable == 0),
                explanation: ($tools[0] | if . == null then "No tool matches this action." else ((.name + ": " + .detail + " Readiness: " + (.readiness // "unknown") + ".") ) end)
            }')
    fi
    if [ "$(printf '%s' "$result" | jq -r '.suitable_first')" = true ]; then suitable_first=$((suitable_first + 1)); fi
    if [ "$(printf '%s' "$result" | jq -r '.suitable_top3')" = true ]; then suitable_top3=$((suitable_top3 + 1)); fi
    if [ "$(printf '%s' "$result" | jq -r '.unmet')" = true ]; then unmet=$((unmet + 1)); fi
    bad=$(printf '%s' "$result" | jq -r '.unsuitable_above_suitable')
    if [ "$bad" -gt 0 ]; then unsuitable_above=$((unsuitable_above + 1)); fi
    if [ -z "$(printf '%s' "$result" | jq -r '.explanation')" ]; then missing_explanation=$((missing_explanation + 1)); fi
    scenarios_json=$(printf '%s\n%s\n' "$scenarios_json" "$result" | jq -s '.[0] + [.[1]]')
    i=$((i + 1))
done

report=$(jq -n --argjson scenarios "$scenarios_json" \
    --argjson total "$total" --argjson first "$suitable_first" --argjson top3 "$suitable_top3" \
    --argjson unsuitable "$unsuitable_above" --argjson unmet "$unmet" \
    --argjson missing "$missing_explanation" '{
        schema:1, total:$total, scenarios:$scenarios,
        suitable_first:$first, suitable_top3:$top3,
        unsuitable_above_suitable:$unsuitable, unmet:$unmet,
        missing_explanations:$missing
    }')
if [ -n "$FILE_OUTPUT" ]; then
    mkdir -p "$(dirname "$FILE_OUTPUT")"
    printf '%s\n' "$report" > "$FILE_OUTPUT"
fi
printf '%s\n' "$report"
