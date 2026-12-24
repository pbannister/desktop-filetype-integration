# Recommendation scenarios

Run on 2026-12-24 with `scripts/capability-scenarios.sh` against the local
catalog, fixtures and sandboxed desktop.  The scenarios are defined in
`dataflow.in/capability-scenarios.json`.  The report records the goal, input,
conditions, suitable and unsuitable outcomes, expected explanation and observed
top three for every scenario.

## Summary against baseline

The 21 scenarios cover text, scanned and mixed PDFs; embedded images and whole
pages; single and multiple pages; reading, annotation and graphics editing;
missing components; no recorded capability; import steps; and evidence scope.

| Measure | Result |
| --- | --- |
| Scenarios run | 21 |
| Suitable first result | 21 of 21 |
| Suitable top-three result | 21 of 21 |
| Scenarios with unsuitable tools above suitable tools | 0 |
| Unmet goals | 0 |
| Missing explanations | 0 |

Evidence coverage is reported separately by `filetype catalog coverage`:
25 of 25 PDF claims have documented sources, 5 claims have a reviewed tested
pass, and there are no missing references, conflicting results, outdated
reviews or version mismatches.

## Scenario families

| Family | What the explanation must establish |
| --- | --- |
| Text, scanned and mixed PDFs | Direct extraction and OCR differ; sampled pages limit conclusions |
| Embedded images and whole pages | Extraction and page rendering answer different output goals |
| Page management | Focused page arrangers rank above general conversion tools |
| Reading, annotation and graphics editing | Native viewers, import steps and potential losses stay visible |
| Missing components | The missing command is named and readiness is not claimed |
| Evidence scope | Documented, tested, curated and unresolved records remain separate |
| No recorded capability | Ordinary applications remain available and the gap is honest |

The baseline is recorded before any ranking change, so a later change can be
compared scenario by scenario using the same fixture revisions, application
inventory, catalog revision and environment.
