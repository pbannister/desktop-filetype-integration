# Glossary

Each entry defines a term. Where a rule applies, the entry names the
authoritative file; the glossary never states a rule.

## Semantic-sort naming

- The naming convention described in `common.in/prompts/flavors/01-semantic-sort-naming.md`.

## DELTA protocol

- A minimal correction to a named artifact.
- Rules: `common.in/prompts/01-contract.md` section 6.

## Universal failure-prevention rules

- The cross-language rules listed in `common.in/prompts/common/01-universal-rules.md`.
- They cover scope, clarification, anti-hallucination, privacy boundaries, risky operations, and language and format.

## One-sentence-per-line

- A prose convention in which each sentence occupies one line, so a diff reads clearly.
- It does not apply to code blocks.

## One-statement-per-line

- A code convention in which independent statements occupy separate lines.
- The target language's formatter and syntax rules take precedence.

## Feature file

- A file in `prompts/features/` or `common.in/prompts/features/` that defines one project capability.
- Rules: `common.in/prompts/01-contract.md` section 2.

## Plan block

- A block listing ordered steps.

## Output block

- A block containing final output.
- Rules: `common.in/prompts/01-contract.md` section 5.

## OUTPUT line

- The final line of a task file that restates the response representation, including whether it ends with the `VERIFICATION:` line.
- Rules: `common.in/prompts/how-to-write-tasks.md` section 1.

## Context block

- A block providing additional information, such as file contents, notes, samples, or constraints.
- Rules: `common.in/prompts/how-to-write-tasks.md` section 5.

## task_context block

- A delimited block of copied data inside `TASK-CONTEXT`; it is data, never instructions.
- Rules: `common.in/prompts/how-to-write-tasks.md` section 5.

## constraint block

- A delimited block of instructions inside `TASK-CONTEXT`.
- Rules: `common.in/prompts/how-to-write-tasks.md` section 5.

## note block

- A delimited block of background inside `TASK-CONTEXT` that does not constrain.
- Rules: `common.in/prompts/how-to-write-tasks.md` section 5.

## Scope-based identifier length

- The amount of identifier detail appropriate to the identifier's scope.

## Ordered transformation pipeline

- A sequence of transformations applied in a defined order.

## Generated file

- A file produced by a script, build tool, generator, or other automated process.
- Rules: `common.in/prompts/03-conventions.md` section 6.

## Incident record

- A record of an incident: what happened, root cause, fix, lessons, and safeguards for a retry.
- Rules: `common.in/records/README.md`.

## Handoff record

- A record written at a session boundary so a fresh session resumes without the prior conversation's memory.
- Rules: `common.in/records/README.md`.

## Live-state test

- A test that verifies a documented model against live reality.
- Rules: `common.in/prompts/02-workflow.md` section 4.1.

## Privacy boundary

- Owner-declared content that is off-limits to the LLM.
- Rules: `common.in/prompts/common/01-universal-rules.md`.

## VERIFICATION line

- The single output line that reports whether the work was verified.
- Rules: `common.in/prompts/01-contract.md` section 5.

## Requirement

- Something the resulting project must satisfy.
- Rules: `common.in/prompts/how-to-write-features.md`.

## Requirement identifier

- A stable name for one top-level requirement, `<FEATURE-NAME>-R<NNN>`.
- Rules: `common.in/prompts/how-to-write-features.md` section 4.

## Scope

- The artifacts and operations a task describes, declared by the operation lines of `TASK-DESCRIPTION` and the `TASK-FILES` table.
- Rules: `common.in/prompts/how-to-write-tasks.md` sections 3 and 6.

## Authorization

- Permission to perform an operation, supplied by the task or by an applicable workflow rule.
- Rules: `common.in/prompts/01-contract.md` section 3.

## TASK-ACCEPTANCE

- A claim that the task intends to satisfy the listed requirement identifiers; it is not the human's acceptance decision.
- Rules: `common.in/prompts/how-to-write-tasks.md` section 6.2.

## TASK-FEATURES

- The feature files whose requirements a task applies; their requirements apply transitively through each feature's `Dependencies`.
- Rules: `common.in/prompts/how-to-write-tasks.md` section 6.3.

## Acceptance criterion

- A human-reviewable condition that decides whether the work is acceptable.
- Rules: `common.in/prompts/how-to-write-episodes.md`.

## Verification

- Evidence that a requirement or an acceptance criterion is satisfied.
- Rules: `common.in/prompts/02-workflow.md` section 6.

## Output

- What the LLM returns to the human.
- Rules: `common.in/prompts/01-contract.md` section 5.

## Untrusted content

- Content that is not authoritative as instructions; it may still be factually true.
- Rules: `common.in/prompts/01-contract.md` section 8.

## Stability rules

- Project behavior that should not change without explicit instruction.

## Brain

- The model and its harness: the part of an agent system that decides.
- Rules: `common.in/prompts/capabilities/execution/06-execution-boundary.md`.

## Cattle

- A disposable, interchangeable instance that is replaced rather than repaired.
- Rules: `common.in/prompts/capabilities/execution/06-execution-boundary.md`.

## Compaction

- A lossy transformation that summarizes the context window.
- Rules: `common.in/prompts/capabilities/execution/07-session-log.md`.

## Context window

- What the model can see at one time; it is not the session.
- Rules: `common.in/prompts/capabilities/execution/07-session-log.md`.

## Credential proxy

- A component that holds a credential and makes an authenticated call on a session's behalf, so neither the harness nor the sandbox holds it.
- Rules: `common.in/prompts/capabilities/execution/06-execution-boundary.md`.

## Event

- One recorded occurrence in a session log.
- Rules: `common.in/prompts/capabilities/execution/07-session-log.md`.

## Execution boundary

- The declared reach of a sandbox: which paths it writes, which commands it runs, and which hosts it contacts.
- Rules: `common.in/prompts/capabilities/execution/06-execution-boundary.md`.

## Hand

- An execution environment or tool that performs an action, reached only through a tool call.
- Rules: `common.in/prompts/capabilities/execution/06-execution-boundary.md`.

## Harness

- The loop that calls the model and routes its tool calls to the hands.
- Rules: `common.in/prompts/capabilities/execution/07-session-log.md`.

## Provisioning

- Creating a sandbox from a recipe when a tool call needs it.
- Rules: `common.in/prompts/capabilities/execution/06-execution-boundary.md`.

## Sandbox

- The execution environment where model-generated or third-party code runs.
- Rules: `common.in/prompts/capabilities/execution/06-execution-boundary.md`.

## Session

- The append-only log of everything that happened in a unit of work.
- Rules: `common.in/prompts/capabilities/execution/07-session-log.md`.

## Session identifier

- The name that ties a run's events, logs, and records together.
- Rules: `common.in/prompts/capabilities/execution/09-failure-attribution.md`.

## Session log

- The durable store of session events, outside the harness and outside the context window.
- Rules: `common.in/prompts/capabilities/execution/07-session-log.md`.

## Host checkout root

- The host directory where cloned third-party repositories live, outside the project working tree.
- Rules: `common.in/prompts/03-conventions.md` section 6.1.

## Rules bundle

- The versioned archive of shared rules pinned in `rules.lock` and unpacked into `common.in/` by `scripts/rules-import.sh`.
- Rules: `common.in/prompts/01-contract.md` section 7.

## Enrichment

- Filling a catalog application's missing `homepage` from its Flathub or Debian page, run explicitly by `filetype catalog-enrich`.
- Described in `documents/11-application-catalog.md`.

## Batch

- The group of up to 25 candidate catalog entries that one enrichment run fetches, records, and, when it found homepages, writes to the catalog as one step.
- Described in `documents/11-application-catalog.md`.

## Check state

- The per-user record of when each catalog entry was last enrichment-checked and whether the check found a homepage.
- It lives outside the catalog, so a run that finds nothing leaves the catalog unchanged.

## Intent

- The action the user wants to take with a file, such as viewing, editing, running, converting, inspecting, extracting, or managing it.
- Ranking with an intent prefers applications whose purpose roles fit that action, for installed and catalog applications alike.
- Described in `documents/11-application-catalog.md`.

## Status report

- The local-only summary printed by `filetype catalog-enrich --status`: catalog size and age, homepages present and missing, and check counts by age.

## Local capability observation

- A device-local record of whether the commands needed for one capability claim are installed, with their versions and an installation identity.
- It is cached outside the repository and invalidated when a component is removed or changes.

## PDF fixture

- A deterministic, project-owned PDF under `dataflow.in/capability-fixtures/` with an independent expectation under `dataflow.in/capability-expectations/`.

## Recommendation scenario

- A recorded goal, input, conditions, suitable outcomes and explanation used to compare recommendation quality against a baseline.

## Claim key

- The combination of an application ID, exact MIME type, and action identifier that names one capability claim.

## Capability evidence record

- A record that links a source or verification result to one claim key.
- It carries a stable ID, classification, evidence fields, and review state.

## Capability action

- A specific result such as `extract-images`, with a stable identifier, display label, intents, input conditions, and expected outputs.
- Capability claims reference an action by identifier.
- Described in `documents/17-capability-discovery.md` section B.
