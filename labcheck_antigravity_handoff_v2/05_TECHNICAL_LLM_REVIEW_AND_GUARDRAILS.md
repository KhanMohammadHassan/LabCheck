# 5. Technical LLM Review of ADR-001 — Approved with Guardrails

**Source:** Owner-provided Technical LLM review in the existing Gemini conversation `LabCheck Technicle LLM`.  
**Review verdict:** ADR-001 Option B approved with targeted architectural guardrails.  
**Decision:** Use browser-native workspace, reuse C evaluation core (`CORE_OBJS`), and use a two-stage ephemeral sandbox/grading boundary.

## 5.1 Two-stage grading separation

Approved with strict data separation:

- Stage 1 untrusted sandbox receives student `solution.c` and the current test input stream only. It must never receive `reference.c`, hidden `tests/*.out`, hidden `tests/*.files`, or any expected-answer material.
- Stage 1 compiles and runs the student's code inside the isolated runtime, returning bounded stdout, stderr, status/timing and declared artifacts.
- Stage 2 trusted control/grading plane performs byte-safe comparisons against hidden expected stdout/files using the existing comparator semantics. Stage 2 does not execute student code.
- Preserve binary/NUL-safe output. Use Base64 or bounded raw files between stages; never rely on lossy UTF-8 JSON strings for arbitrary C output.
- For `EXP12-Q01` `encrypted.txt`, use no-follow safe file handling, `lstat()`/`fstat()`, and require a regular file (`S_ISREG`). Reject symlink/FIFO/device/directory artifacts. Bound size and compare bytes exactly.
- The Technical LLM proposed worker modes `sandbox-batch` and `grade-batch`. Names are implementation choices, but code/API must make trust boundary explicit. Existing code may not expose a function literally named `evaluator_compare_outputs()`; inspect headers/source and prove exact comparator parity before choosing/refactoring APIs.

**Important refinement:** hidden `.in` should preferably be delivered to the student process through stdin/pipe and not left as a discoverable file in the student's working directory. Never expose expected `.out` or `.files` to Stage 1. A fresh work directory per test plus process-group cleanup and read-only source/binary helps prevent cross-test contamination.

## 5.2 gVisor in Hyper-V

- Test gVisor/runsc on the actual Hyper-V Ubuntu VM, starting with `systrap` unless environment checks indicate otherwise.
- `systrap` is expected not to require `/dev/kvm`; nevertheless, verify this empirically on the target kernel/runtime rather than relying on a statement in the report.
- Test `RLIMIT_FSIZE`, `RLIMIT_AS`, `RLIMIT_CPU`, process-group `kill(-pgid, SIGKILL)`, cleanup and GCC compile latency.
- Run a 12-test batch benchmark and compare with the current `LABCHECK_COMPILE_TIMEOUT_MS` (reported as 5,000 ms).
- If gVisor fails or compile overhead approaches the timeout, benchmark alternatives. Hardened `runc` with network disabled, capabilities dropped, no-new-privileges, PID/CPU/memory/read-only limits, custom seccomp, AppArmor and user namespaces is a fallback candidate, not an automatically equivalent security boundary. Document residual risks and obtain independent reviewer + owner acceptance before public execution.

## 5.3 Compile-once strategy

Approved in principle: compile once per submission within one ephemeral Stage 1 sandbox, then run test inputs sequentially to reduce repeated container startup cost. Before each test:
- fresh working directory;
- source/binary made non-writable to student code (permissions alone are not enough if the directory/owner allows replacement; enforce ownership and directory permissions);
- no expected outputs mounted;
- process group and descendants reaped;
- bounded captured output/artifact;
- destroy the container/runtime after the job.

Prove no test can contaminate later tests by changing files or leaving background processes. If not safely achievable, use separate ephemeral execution per test and benchmark.

## 5.4 Control plane and DB

Recommended baseline:
- Uvicorn `--workers 1` initially.
- Global async execution semaphore: start at 3; benchmark before 4.
- SQLite WAL, `synchronous=NORMAL`, `foreign_keys=ON`, `busy_timeout=5000`.
- `labcheck-execd` narrow Unix socket under `/run/labcheck-execd/`, directory `0750 root:labcheck-web`, socket `0660 root:labcheck-web` (verify group and service permissions in the actual VM).
- No direct Docker socket or broad sudoers rules from FastAPI.
- Validate challenge IDs against the canonical challenge inventory. The supplied Technical LLM copy contains a visibly truncated/malformed regex snippet in this area; do not copy that malformed regex. Generate/validate against actual canonical IDs and tests.

## 5.5 Frontend editor supply chain

- CodeMirror 6 is preferred for the browser-native editor.
- Bundle pinned dependencies once on a development machine, not on the production VM; no runtime CDN dependency.
- The reviewed dependency set included `@codemirror/state`, `@codemirror/view`, `@codemirror/commands`, `@codemirror/language`, and `@codemirror/lang-cpp` (C syntax support). Verify current package versions, licenses and exact bundling requirements before adopting.
- Commit generated JS/CSS assets under a clear vendor/static path with version and SHA-256 checksum recorded. Do not install Node/npm on `labcheck-server` by default.

## 5.6 Product spec amendments to incorporate

1. **Configurable Secure cookie:** `COOKIE_SECURE=false` only for local HTTP testing over SSH tunnel; `true` for HTTPS deployment. Keep HttpOnly and SameSite controls, CSRF protection.
2. **Atomic attempt numbers:** DB unique constraint `UNIQUE(user_id, challenge_id, attempt_no)`; allocate inside `BEGIN IMMEDIATE` plus active-job guard to handle double-clicks/races.
3. **XSS-safe diagnostic rendering:** all GCC diagnostics, student stdout/stderr, and artifact previews use `textContent`/auto-escaped templates; never `innerHTML` for untrusted output.

## 5.7 Owner decisions recommended by reviewers

- Use verified `data/challenges/` tree (21/21 bundles, 112/112 cases) as locked challenge data baseline. Keep official question wording, I/O contract, source/provenance notes separate.
- Generic user identity: username/email + display name; optional roll number and cohort. Include nullable cohort on users and invites from day one.
- Complete local slices over SSH tunnel at no hosting cost initially. Domain and public ingress are deferred to M15; no domain purchase without owner approval.
- Develop in repo under `portal/`; deploy to `/opt/labcheck-portal` using a deterministic deploy script.
- Remove/retire the old proposed `labcheck-sessionctl`/sudoers approach if it was installed; replace its intended functionality with the narrow `labcheck-execd` broker.

## 5.8 Review evidence required for closure

Antigravity must send reviewers exact source diffs, worker interface schema, test results and sandbox results at the relevant gates. Do not report approval just because a URL was opened or a prompt was submitted. Store review date, reviewer name, questions, blocking comments, disposition, and evidence in `docs/reviews/`.
