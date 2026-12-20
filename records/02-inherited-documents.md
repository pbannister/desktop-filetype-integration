# Record: Inherit Documents Through the Bundle (`v2026-12-08.3`, `v2026-12-08.4`)

## Outcome

The inherited documents moved out of `00-project-skeleton/documents/` and into the `00-project-rules` bundle.
They now unpack into `common.in/documents/` (gitignored), while `documents/` holds only documents this project writes.
The skeleton keeps one document of its own, `documents/README.md`, which indexes the project's documents and points at `common.in/documents/README.md`.

## Decisions

- `documents/` joins `MANIFEST` in `00-project-rules`, so the manifest test catches an inherited document that was forgotten.
- Maintainer-only notes (`eval-portability.md`, `object-index.md`, `10-readability-audit.md`) live in `00-project-rules/notes/` and are not inherited.
- `tools/rules-pin.sh --convert` removes an inherited document copy that is byte-identical to the bundle and keeps a locally edited one.
- The always-loaded context budget moved to 47 KiB (`v2026-12-08.4`) because v2026-12-08.3 grew the baseline to 46,787 bytes.

## Verification

- `make clean` plus a live GitHub Release import of `v2026-12-08.4`; `make context` (`46787/48128 bytes`), `make maturity` (`29/30`), `make test` (`14/14 PASS`), `make site`, and `make check` (`leak-gate: clean`) passed, verified 2026-12-08.
- `00-project-rules` suite: `10/10 PASS`, verified 2026-12-08.

## Commits

- `5f4573c` feat: inherit documents through the versioned bundle in common.in/documents/
- `7cdd172` chore: raise the always-loaded context budget to 47 KiB

## Follow-up (2026-12-08): the context budget counts local rules

`scripts/context-budget.sh` measured only the common baseline and `AGENTS.md`, so a project's own always-applied rules were invisible to it. `v2026-12-08.5` states that the budget covers the entry point, the common baseline, and `prompts/[12][0-9]-*.md`, and the script now counts those files and accepts a local limit in `prompts/10-project.md`. Verified 2026-12-08: `make context` reports `47005/48128 bytes`; `make test` 14 of 14 passed.

## Follow-up (2026-12-08): per-layer feature numbering

Moving the shared features into `common.in/` left gaps in a project's local feature numbering. `v2026-12-08.6` makes feature numbers unique per layer, and `v2026-12-08.7` makes the validator fixture independent of a project's numbering. The skeleton has one local feature (`01-site-build.md`), so it needed no renumbering; `linux-wm-configure` renumbered its local documents and features.
