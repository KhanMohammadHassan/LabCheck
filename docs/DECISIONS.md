# LabCheck Architectural & Product Decisions Log

## DEC-001: Browser-Native Workspace + Reused C Core + Two-Stage Sandbox (ADR-001 Option B)
- **Date:** 2026-12-12
- **Status:** Accepted (Technical LLM reviewed & approved with guardrails; Owner confirmed in Handoff v2)
- **References:** [ADR-001-product-architecture.md](ADR-001-product-architecture.md), `05_TECHNICAL_LLM_REVIEW_AND_GUARDRAILS.md`
- **Decision:**
  - Replace the `ttyd` + `ncurses`/Vim terminal prototype as the primary student UX with a browser-native FastAPI + CodeMirror 6 learning workspace.
  - Reuse the existing headless C11 core (`CORE_OBJS`: `challenge.o`, `compiler.o`, `process_runner.o`, `evaluator.o`) via a thin non-`ncurses` worker (`build/labcheck_eval_worker`) with Base64/raw-byte-safe JSON I/O.
  - Enforce a strict two-stage trust boundary: Stage 1 (untrusted sandbox) compiles and runs student code with test stdin only (`reference.c` and hidden `tests/*.out` never mounted); Stage 2 (trusted grader) compares captured bounded outputs/artifacts against expected data using the C comparators.
  - Keep `./build/labcheck` CLI regression-tested as a local fallback.
  - Retire the dynamic `ttyd`/`labcheck-sessionctl` sudoers approach in favor of a narrow `labcheck-execd` Unix-socket broker (M13).

## DEC-002: Identity, Persistence, & Concurrency Defaults
- **Date:** 2026-12-12
- **Status:** Accepted (Owner Handoff v2 Section 8.2)
- **Decision:**
  - Invite-gated student registration by default.
  - Generic identity (`username`/`email` + `display_name`) with optional `roll_number` and `cohort` on `users` and `invites` from day one.
  - SQLite WAL (`foreign_keys=ON`, `synchronous=NORMAL`, `busy_timeout=5000`), single Uvicorn worker initially, and `BEGIN IMMEDIATE` + `UNIQUE(user_id, challenge_id, attempt_no)` for atomic attempt numbering.
  - Global execution semaphore starts at `3` (benchmark before considering `4`).
  - `COOKIE_SECURE=false` only for local HTTP-over-SSH-tunnel development; `true` for HTTPS.

## DEC-003: Locally Bundled Editor & Repo-Managed Portal
- **Date:** 2026-12-12
- **Status:** Accepted (Owner Handoff v2 Sections 2.5, 5.5, 8.2)
- **Decision:**
  - Develop the web platform under `portal/` inside `/home/labadmin/LabCheck` and deploy deterministically to `/opt/labcheck-portal` (M15/deploy script).
  - Vendor pinned CodeMirror 6 static assets locally with SHA-256 verification; no runtime CDN dependency and no `node`/`npm` on `labcheck-server`.

## DEC-004: M13 Sandbox Runtime — gVisor systrap + Worker Supervision (2026-12-13)
- **Date:** 2026-12-13
- **Status:** Implemented & verified on labcheck-server (Gate D evidence: `docs/reports/2026-12-13_m13_sandbox_gate_d.md`); independent Gate C/D review still pending before public exposure.
- **Decision:**
  - Use gVisor `runsc --platform=systrap` (release-20261207.4) as the Stage-1 runtime in the Hyper-V guest (`/dev/kvm` absent); GCC/execute overhead is negligible vs runc (full 112-test parity through the sandbox: 21/21 ACCEPTED in 6.5s wall). No runc fallback taken.
  - Worker (`labcheck_eval_worker` as container-root) drops each student process to uid/gid 10001 with `RLIMIT_NPROC=32` and /proc task supervision (>32 tasks → process-group SIGKILL, reported as timeout), because gVisor does not fail `fork()` cleanly at pids exhaustion (sentry death verified live).
  - Sandbox containers drop all capabilities except CAP_CHOWN/CAP_SETUID/CAP_SETGID/CAP_DAC_OVERRIDE/CAP_KILL for the worker's own chown/drop/timeout-kill/cleanup duties (each verified necessary live); student processes hold zero capabilities (verified `CapEff=0`).
  - Retire the ttyd `labcheck-sessionctl` sudoers wildcard path (moved to `/root/labcheck-retired-20261213/` with rollback manifest) in favor of the narrow `labcheck-execd` Unix-socket broker.

## DEC-005: Student Compile Profile — Implicit Declarations Are Errors Everywhere (2026-12-13)
- **Date:** 2026-12-13
- **Status:** Accepted & implemented (M14-B; evidence `docs/reports/2026-12-13_m14b.md`)
- **Decision:** Add `-Werror=implicit-function-declaration` to the student GCC profile in `compiler.c`.
- **Rationale:** Host GCC 15 errors on implicit declarations by default while sandbox GCC 13 (Ubuntu 24.04) only warns, so identical submissions classified differently via CLI/local-dev vs sandbox (found via EXP12 symlink fixture in M14-A). The explicit flag aligns both environments on the strict behavior; all 21 reference solutions and the 53-test C suite pass unchanged. Alternative (upgrade sandbox image to Ubuntu 26.04/GCC 15) deferred — flag alignment is smaller and version-independent.
