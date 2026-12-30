# 1. Product Context and Active Architecture Decision

## 1.1 Product

LabCheck is a C programming practical learning platform for first-year engineering students, initially aligned with `FE1VSEC1`.

Locked academic scope from the current validated repository baseline:
- 12 experiments.
- 21 numbered challenges/sub-questions.
- 112 evaluation test cases.
- C11/GCC compilation and the existing C grading behavior.

The authoritative product requirements are in `source/PRODUCT_SPEC_v0.1.md`. The proposed architecture record is in `source/ADR-001-product-architecture_proposed.md`. Preserve terminology and acceptance criteria from those documents.

## 1.2 Student experience

A student should not need to know Linux, SSH, Docker, shell commands, Vim, or server details. Core journey:
1. Sign in or redeem a valid invitation.
2. See a dashboard of experiments/challenges and progress.
3. Open a challenge and read the verbatim official question separately from LabCheck's I/O contract and provenance note.
4. Edit C11 code in a browser-native editor with starter code, syntax highlighting, line numbers, and autosave.
5. Run sample/custom input and see compiler/runtime diagnostics.
6. Submit for official evaluation and receive safe, understandable per-test feedback and marks.
7. Return later and recover drafts, immutable attempts, and progress.
8. Sign out and lose access to authenticated endpoints until signing in again.

Instructor/admin workflows include invitations, account controls, cohort filtering, progress/support views, audit records, system health, and an execution kill switch.

## 1.3 Architecture decision

**Selected direction: ADR-001 Option B — Browser-Native Workspace + Reused C Evaluation Core + Two-Stage Ephemeral Sandbox.**

Option A (`ttyd` + `ncurses` + Vim) was a successful infrastructure/terminal proof of concept but is not the primary student UX. It imposes modal Vim and terminal friction, poor autosave/recovery, and inefficient long-lived interactive containers. Do not invest further in making Option A the product unless the owner explicitly reopens the decision.

Option B consists of:
- FastAPI browser control plane, server-rendered or modular static frontend, authentication, DB persistence, challenge metadata, drafts, attempts, and admin functions.
- Browser-native editor (CodeMirror 6 preferred, bundled locally; no runtime CDN dependency).
- Thin headless C worker linked against the existing reusable C evaluation core (`CORE_OBJS`), not a Python reimplementation of grading rules.
- Ephemeral execution sandbox per Run/Submit job.
- A strict two-stage trust boundary: untrusted compile/execute stage never sees hidden expected outputs or `reference.c`; trusted grading stage compares captured bounded outputs/artifacts against hidden expected data without executing student code.
- Narrow privileged `labcheck-execd` Unix-socket broker. The web app must never receive Docker socket access, Docker group membership, arbitrary shell execution, or wildcard sudo permission.
- Existing `./build/labcheck` stays available and regression-tested.

## 1.4 Architecture decision status

The Technical LLM's review approved Option B with guardrails detailed in `05_TECHNICAL_LLM_REVIEW_AND_GUARDRAILS.md`. The owner has directed the project to proceed on this complete-product architecture. Treat Option B as the active direction for implementation. Record this in an ADR decision log with date, rationale, reviewer references, and any unresolved items. The original ADR and Product Spec are preserved in `source/`; this handoff captures the later review/decision state. Do not misrepresent unverified assumptions as proven facts.

## 1.5 Capacity assumptions

The review suggests a 6-vCPU / approximately 7.2-GiB VM can support many concurrent readers/editors because these activities do not need execution containers. It suggests starting with 3 concurrent execution workers and benchmarking whether 4 is safe. Treat any `50+` concurrent student figure as an unverified capacity hypothesis, **not a promise**. Measure actual memory, CPU, queue latency, compilation latency, and failures under a representative load test before publishing capacity claims.

## 1.6 Product requirements reference

`source/PRODUCT_SPEC_v0.1.md` governs functional requirements, including authentication, dashboard, navigation, problem and I/O pane, editor/autosave, Run/Submit, evaluation feedback, history, recovery, admin/instructor controls, security, retention, and help. If implementation conflicts with it, record the conflict and request reviewer analysis; do not silently weaken the specification.
