# Record: Import Versioned Shared-Rules Bundles into `rules.out/`

## Outcome

Refactored `00-project-skeleton` from tracking 47 vendored copies of shared rules to importing versioned `00-project-rules` bundles (`v2026-12-08.1`) into `rules.out/` (gitignored except `rules.out/.gitkeep`), removing `6,106` lines of duplicated rules, evals, scripts, and validator tests from git.
`rules.lock` now pins the release archive (`project-rules-v2026-12-08.1.tar.gz`) and `MANIFEST.sha256` digests, `scripts/rules-import.sh` (`make rules`, and automatic in `make test`) fetches, caches, verifies, and unpacks the bundle, and `prompts/` holds strictly project-specific rules, glossary terms, features, tasks, and episodes.

## Decisions

- Standardized on `rules.out/` to match the skeleton's `dataflow.out/`, `site.out/`, and `tests.out/` convention for non-version-controlled directories, and added `rules.out/` to contract section 7 required and protected paths.
- Kept a thin `tests/lib/test_helpers.sh` delegate so project tests continue sourcing `lib/test_helpers.sh` without changes while shared helpers live in `rules.out/tests/lib/test_helpers.sh`.

## Verification

- `make clean`, live GitHub Release import (`https://github.com/pbannister/00-project-rules/releases/download/v2026-12-08.1`), `make context` (`45953/47104 bytes`), `make maturity` (`29/30`), `make test` (`14/14 PASS`), `make site`, and `make check` (`leak-gate: clean`) passed, verified 2026-12-08.

## Commits

- `1d83d42` feat: import versioned shared-rules bundles into rules.out/
- `8eb9c71` refactor: rename imported rules directory from rules.out/ to common.in/

## Correction (2026-12-08)

Renamed the non-version-controlled directory for imported common rules from `rules.out/` to `common.in/` (`v2026-12-08.2`), reflecting that the bundle is an imported input of common rules rather than generated project output; verified 2026-12-08 (`14/14 PASS`).
