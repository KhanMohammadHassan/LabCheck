# 3. Full Product Roadmap and Vertical Slices

This plan replaces the earlier rapid invite-only terminal beta. A limited invite-only cohort is a release validation stage only after the full safety and durability foundations pass; it is not the product definition.

## M11 — Browser-native product foundation and C core adapter

1. Reconcile the repository and baseline.
2. Create `portal/` inside the repository with clear frontend/backend/test/config boundaries.
3. Inspect the C core APIs and Makefile. Identify reusable `CORE_OBJS`; ensure the new worker has no ncurses dependency.
4. Design a bounded JSON input/output contract and robust error handling. Treat JSON as UTF-8 but preserve arbitrary program output bytes using Base64 or bounded raw artifacts.
5. Implement `build/labcheck_eval_worker` as a thin adapter over the existing C compiler/process/evaluator logic. Do not rewrite grade semantics in Python.
6. Build Slice 1 end-to-end for `EXP01-Q01` and `EXP04-Q02`: invite/local auth, SQLite migration, dashboard/experiment/challenge route, CodeMirror-based workspace, draft autosave, sample/custom Run, Submit, result history, and E2E tests in a development-only mocked or disabled execution configuration until M13 passes.
7. Keep the existing CLI unmodified in behavior and passing.

**M11 acceptance:** a student can sign in locally, see a dashboard, open an enabled challenge, read official wording and I/O contract separately, edit C code, autosave, and use the tested worker contract in a safe development environment. No hidden test material is exposed.

## M12 — Identity, authorization, persistence, and complete student workflows

- Invite-gated accounts; registration by invite, secure password hashing (Argon2id preferred), generic error messages, rate limiting, account disable/revocation, logout, CSRF.
- Identity: generic username/email + display name; optional roll number and cohort. Include cohort fields for users and invites from the beginning.
- Server-stored opaque session tokens; store only token hashes. HttpOnly, SameSite=Lax; configurable Secure cookie flag: false only for local HTTP-over-SSH testing, true over HTTPS.
- SQLite WAL, foreign keys, busy timeout; DB migrations; transaction safety. Enforce `UNIQUE(user_id, challenge_id, attempt_no)` and allocate attempt numbers within `BEGIN IMMEDIATE` plus an active-job guard.
- Drafts, immutable source snapshots for official attempts, per-test results, progress, settings, invites, and audit logs.
- CodeMirror 6 or other selected editor is bundled locally, pinned, checksummed, and has no runtime CDN dependency. No Node/npm on server unless justified.
- XSS-safe display: diagnostics/stdout/stderr/artifact previews through `textContent` or auto-escaped templates, never `innerHTML` with untrusted text.

**M12 acceptance:** authentication/authorization and persistence tests prove isolation between users; drafts and attempts survive restart/sign-out; CSRF, rate limiting, revoke/logout work; DB backup/restore tested.

## M13 — Execution isolation and privileged broker (critical release gate)

1. Threat model arbitrary hostile C programs.
2. Evaluate gVisor/runsc in the actual Hyper-V Ubuntu VM. Test `systrap` (do not assume KVM/nested virtualization is available). Verify GCC and exact runtime behavior.
3. Test `RLIMIT_FSIZE`, `RLIMIT_AS`, `RLIMIT_CPU`, process-group cancellation `kill(-pgid, SIGKILL)`, PID/memory/CPU/output/time limits, and batch wall time. Benchmark GCC compile time against the existing 5,000 ms compile timeout.
4. Implement two-stage architecture:
   - **Stage 1 untrusted:** compile and execute the student program in an ephemeral sandbox. It must not receive `reference.c`, hidden `tests/*.out`, hidden artifact expectations, or access to the host/other students. Supply test input through stdin/pipe or a controlled interface; do not expose hidden input files as discoverable filesystem paths to student code.
   - **Stage 2 trusted:** outside the untrusted sandbox, compare bounded captured stdout/artifact bytes against hidden expected outputs using the existing comparator semantics. Stage 2 must never execute student code.
5. Build `labcheck-execd`, a narrow privileged broker reachable via a Unix socket, suggested directory `/run/labcheck-execd/` mode `0750`, socket `0660 root:labcheck-web` (verify service-group setup). Strict schema: enum mode, validated challenge ID from canonical allowlist, source <=64 KiB, custom input <=64 KiB, internally generated job IDs. No arbitrary paths, host commands, shell strings, container names, `systemctl` requests, or arbitrary Docker parameters.
6. The portal must not access `docker.sock`, join Docker group, or use sudoers wildcards. Retire the proposed `labcheck-sessionctl` approach if present after checking current state.
7. Test malicious program cases: infinite loop, memory bomb, fork bomb, file-size/output flood, symlink/FIFO artifact attack, filesystem escape probes (`/etc/passwd`, `/var/run/docker.sock`, portal files), network egress/scan, signal attack, attempts to read hidden outputs/reference files, cross-user/workspace access, and container cleanup.

**M13 acceptance:** sandbox behavior is empirically verified on the actual VM; no public student code execution until all critical tests pass and the reviewers have examined the evidence. If gVisor fails, document fallback options. Hardened runc alone is not automatically an equivalent security boundary; obtain independent security review and owner decision before any public execution if a weaker fallback is proposed.

## M14 — Generalize all challenges, admin, operations, and quality

- Generalize worker/API/UI to all 12 experiments, 21 challenges, 112 cases.
- Ensure `EXP12-Q01` creates `encrypted.txt` with exact required bytes and no trailing newline; safely collect only a regular file.
- Artifact safety: use `lstat()`/`O_NOFOLLOW` (and nonblocking safe open strategy), then `fstat()` and require `S_ISREG`; enforce size bounds. Reject symlinks/FIFOs/devices/directories.
- Base64/raw bounded capture for stdout/stderr to preserve NUL and arbitrary bytes; never truncate at first NUL or misdecode invalid UTF-8.
- Admin dashboard: invite management, user/cohort controls, disable/revoke, execution kill-switch, queue/worker status, system health, progress/export, immutable audit records.
- Help pages for C11, common GCC errors, whitespace comparator, float tolerance, output prompt pitfalls, EXP12 file requirements, and distinction between LabCheck practice marks and college marks.
- Observability without leaking credentials, hidden tests, or other students' source.
- Browser E2E, accessibility, recovery, DB backup/restore, load tests and fault injection.

**M14 acceptance:** all challenge flows pass web-worker API/UI E2E parity tests; recovery and admin actions work; resource usage and concurrency measured.

## M15 — Deployment, private acceptance cohort, and release

- Decide domain and budget; no purchase/subscription without owner authorization.
- HTTPS, Secure cookies, trusted proxy settings, Nginx hardening, request-body limits (`256 KiB` at Nginx and stricter endpoint-specific limits in app), timeouts, rate limits.
- Cloudflare Tunnel or another reviewed ingress; never expose Docker, broker socket, database, ttyd, or FastAPI port directly.
- systemd least privilege, service health, backups, update/rollback, incident runbook, monitoring.
- Invite-only student acceptance cohort after security gates; then owner decides wider release.

**M15 acceptance:** HTTPS public site; internal ports inaccessible publicly; end-to-end student workflow; security tests; restore/rollback; operations docs; explicit owner release sign-off.

## Vertical-slice order recommended by ADR

1. Slice 1: headless C core adapter + local auth/DB vertical path for `EXP01-Q01` and `EXP04-Q02`.
2. Slice 2: M13 runsc test and `labcheck-execd` privileged broker.
3. Slice 3: generalize all 21 challenge bundles + attempt history + EXP12 artifact preview.
4. Slice 4: admin console, observability, concurrency/load test, deployment hardening.

## Capacity

Start with a configured global execution semaphore of 3. Measure before considering 4. A target of 50+ concurrent readers/editors is plausible only as a hypothesis because reading/editing avoids sandbox containers; demonstrate with load tests before advertising. Record active users, request latency, queue time, compile latency, RAM, CPU, disk, failures, and recovery behavior.
