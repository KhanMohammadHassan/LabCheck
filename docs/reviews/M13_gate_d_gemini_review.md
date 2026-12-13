# Gate D Review — Gemini Technical LLM

- **Gate:** B/C/D retrospective (packet: `docs/reviews/M13_gate_d_review_request.md`)
- **Commit reviewed:** `b8d86a4` (evidence summary supplied in chat; packet in repo)
- **Date:** 2026-12-13 · **Reviewer:** Gemini (`LabCheck Technicle LLM`)
- **Conversation:** https://gemini.google.com/app/f9e28e46167cf120
- **Verdict:** **BLOCK** (hold before M14/M15 and public student execution)
- **Capture method:** sent via owner's logged-in Chrome (browse), response extracted in full 2026-12-13. Disposition: `docs/reviews/M13_gate_d_disposition.md`.

---

Gemini said

VERDICT: BLOCK (Hold before M14/M15 and public student execution)

The overall Option B architecture, gVisor/runsc (systrap) benchmark results, and retirement of labcheck-web-sessionctl are strong progress. However, this audit identifies 6 blocking defects—including a Critical compiler privilege flaw that allows trivial exfiltration of hidden /job/inputs/* files and potential Stage-1 worker takeover, a High thread-bomb bypass of the /proc supervisor, a High setsid() cross-test survivor leak, and a High SQLite concurrency hazard under FastAPI.

Do not begin M14 public-readiness work or expose execution to students until B1–B6 are fixed and verified.

1. Blocking Findings
B1. Compiler (gcc) Runs as Container Root (uid 0) With CAP_DAC_OVERRIDE

Severity: CRITICAL (Blocking)

Evidence: The Stage-1 container runs labcheck_eval_worker as container root with --cap-add=CAP_CHOWN,CAP_SETUID,CAP_SETGID,CAP_DAC_OVERRIDE,CAP_KILL and compiles untrusted solution.c before dropping to uid 10001. Hidden test inputs live in /job/inputs/* (0600 root:root inside 0700 root:root).

Impact:

Trivial hidden-input exfiltration (zero-CVE): Student code can simply include #include "/job/inputs/02.in" (GCC prints hidden test lines verbatim in compile_diagnostics) or __asm__(".section .rodata\n.incbin \"/job/inputs/02.in\"\n"); (GNU as, running as root with CAP_DAC_OVERRIDE, embeds hidden input bytes straight into the student ELF binary so uid 10001 can read or branch on them at runtime). This directly violates the hidden-input confidentiality rule in PRODUCT_SPEC.md.

Stage-1 worker takeover: Any GCC/preprocessor/linker bug or abusive directive runs with uid 0 and all 5 added capabilities, allowing a compromised compiler to kill the worker, spoof Stage-1 JSON output (ACCEPTED / fake stdout), or attack grade-batch.

Exact Recommended Fix:

Add a dedicated, unprivileged compiler account in the sandbox image (e.g., compiler, uid/gid 10002, distinct from student 10001 and worker 0).

Before compiling, worker copies solution.c into /work/compile/solution.c (0700 10002:10002) so 10002 has zero visibility into /job (0700 root:root).

Inside compiler_compile() (or worker's compile wrapper), drop the gcc child to 10002:10002 (setgroups(0, NULL) -> setresgid -> setresuid -> verify getresuid/getresgid -> prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) -> clean envp[] allowlist -> RLIMIT_AS/RLIMIT_FSIZE/RLIMIT_CPU/RLIMIT_NOFILE/RLIMIT_NPROC).

After gcc exits 0, worker verifies the compiled output via lstat() (S_ISREG, not symlink), copies or moves it into a root-owned 0755 directory (/work/bin/submission), and sets 0:0 0555. Remove /work/compile before running tests.

Verifying Tests:

Submit #include "/job/inputs/02.in" -> must fail compilation with Permission denied and leak zero bytes of 02.in.

Submit __asm__(".incbin \"/job/inputs/02.in\""); -> must fail assembly with Permission denied.

Submit #include "/dev/zero" -> must fail cleanly within compile timeout/memory cap without hanging broker.

Inspect compiler child /proc/self/status (unit/integration test): Uid: 10002, CapEff: 0000000000000000, NoNewPrivs: 1.

B2. Thread-Bomb Bypass of /proc Supervision & setsid() Cross-Test Orphan Survival

Severity: HIGH (Blocking)

Evidence:

Fork supervision polls /proc/*/status every 5 ms, counting matching UID 10001 entries (> 32 triggers kill(-pgid, SIGKILL)), while container --pids-limit=256.

wait_child_with_timeout() (src/process_runner.c:246-254) returns immediately when the direct child exits (WIFEXITED), without killing the process group. On timeout/supervision trigger, it only calls kill(-pgid, SIGKILL).

Impact:

Thread bomb defeats supervision completely: Linux /proc/*/status has one directory per process (TGID), not per thread (TID)—yet Docker --pids-limit=256 counts all threads. A while(1) pthread_create(...) bomb leaves /proc/*/status showing 1 PID (<= 32), completely bypassing supervision and crashing the gVisor sentry (worker_exit=2)! Even an exponential fork() bomb can cross 256 tasks inside a 5 ms poll gap.

Process-group escape & cross-test survivor: A student binary that executes if (fork() == 0) { setsid(); ... } return 0; exits cleanly on Test 1 while its setsid() child survives untouched into Tests 2–12 (neither normal exit nor kill(-pgid, SIGKILL) kills a process in a new session/pgid). That survivor can interfere with Test 2's /work dir (same UID 10001), burn CPU/RAM, or trip Test 2's /proc threshold.

Exact Recommended Fix:

Count threads, not just PIDs: When scanning /proc/<pid>/status for Uid: 10001, parse and sum the Threads: field (or count /proc/<pid>/task/*) and shorten the poll interval to 1–2 ms (or 500 µs while task count > 1). Raise --pids-limit headroom (e.g., 512) so the supervisor wins the race before sentry OOM/pids-limit death.

Unconditional UID-wide reap after every test (including exit(0)): After every test run completes—whether normal exit, crash, or timeout—run a mandatory cleanup pass that kills every task owned by UID 10001 regardless of pgid/sid: fork a tiny helper that drops to 10001:10001 and invokes kill(-1, SIGKILL) (which atomically kills all UID 10001 processes in the container), then verify zero /proc entries remain with UID 10001 before starting the next test.

Optional (strongly recommended for FE1VSEC1 sandbox mode): Install a minimal read-only seccomp-BPF filter in eval_worker child (post-drop, pre-execv) returning EPERM/EAGAIN on fork/vfork/clone/clone3 (keeping process_runner unit tests unaffected via a worker flag --disallow-fork).

Explicitly classify worker/sentry crash: If docker run exits with unexpected worker code (e.g., sentry death exit 2) after compilation succeeded, log an alert in execd and ensure it cannot loop or stall the queue.

Verifying Tests:

Hostile C test: pthread_create bomb (500 detached threads) -> must be contained cleanly without crashing sentry or returning infra_error; subsequent valid job must pass immediately.

Hostile C test: triple-fork bomb (while(1){fork();fork();fork();}) -> contained cleanly, zero leftover containers/tasks.

Hostile C test: Test 1 spawns setsid() child sleeping 5s and exits 0; Test 2 checks /proc for any other 10001 process -> must see 0 survivors.

B3. Shared SQLite Connection (check_same_thread=False) Under FastAPI + BEGIN IMMEDIATE

Severity: HIGH (Blocking before M14)

Evidence: Portal uses FastAPI (1 Uvicorn worker) with a shared SQLite connection (check_same_thread=False) and explicit BEGIN IMMEDIATE for attempt_no allocation.

Impact: Even with --workers 1, FastAPI runs synchronous (def) endpoints and blocking helpers across an AnyIO threadpool (up to 40 threads). Sharing one sqlite3.Connection across threads shares a single transaction state inside libsqlite: Thread A's BEGIN IMMEDIATE can be prematurely committed or rolled back by Thread B, or fail with sqlite3.OperationalError: cannot start a transaction within a transaction. Similarly, holding BEGIN IMMEDIATE across any await in an async def route breaks concurrent coroutines on the same event loop.

Exact Recommended Fix:

Remove the global shared connection. Open a dedicated sqlite3.connect(db_path, timeout=5.0, isolation_level=None) per operation/request (setting PRAGMA foreign_keys=ON; PRAGMA busy_timeout=5000; on open; PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; once at startup) and close it in a finally block.

Use explicit BEGIN IMMEDIATE / COMMIT / ROLLBACK strictly inside short, purely synchronous transactions (never hold a DB transaction open across an execd IPC call or await).

Use a two-step submission flow: (a) acquire per-user in-memory asyncio.Lock (or atomic DB row check), (b) call execd outside any DB transaction, (c) persist the immutable attempt inside one short BEGIN IMMEDIATE transaction allocating attempt_no = COALESCE(MAX(attempt_no), 0) + 1.

Verifying Test:

Concurrent pytest/asyncio stress test firing 20 simultaneous requests (10 draft saves + 10 submits for the same user and 5 different users) -> assert zero OperationalError / IntegrityError, strict contiguous attempt_no per (user_id, challenge_id), and zero lost writes.

B4. Untrusted Stage-1 -> Host grade-batch C Parser Surface & Payload-Cap Mismatch

Severity: HIGH (Blocking)

Evidence:

grade-batch runs outside the sandbox on the trusted host using a hand-rolled C minimal JSON parser (8 MiB cap) to parse Stage-1 JSON emitted from inside the untrusted sandbox container.

Schema allows output_limit_bytes up to 1 MiB and artifacts <= 4, while execd caps container stdout at 16 MiB and grade-batch caps JSON input at 8 MiB.

Impact:

Sandbox-to-host memory safety surface: Any bug in the hand-rolled C parser (unbounded recursion on [[[[..., integer overflow, NUL-byte truncation, out-of-bounds escape handling) becomes a host memory-corruption vector if Stage-1 is ever tampered with.

Deterministic truncation / parse failure on valid limits: At output_limit_bytes = 1 MiB, a single test flooding stdout + stderr produces ~2.67 MiB of Base64; across 8–12 tests that is 21–32 MiB, overflowing both grade-batch's 8 MiB cap and execd's 16 MiB cap, causing legitimate limit-hitting runs to fail as infra/parse errors!

Exact Recommended Fix:

Align and mathematically bound payload limits: Cap output_limit_bytes in execd to 131072 (128 KiB, or 65536 matching common.h), cap each collected artifact to 65536 bytes, and enforce the invariant: max_tests * (2 + max_artifacts) * max_bytes * 4/3 + 256 KiB <= grade_batch_cap <= execd_stdout_cap.

Validate Stage-1 JSON in execd (Python) before passing to C grade-batch: Enforce exact schema, types, Base64 validity, and size in memory-safe Python first; fail closed (never forward truncated stdout if 16 MiB cap is hit).

Harden and fuzz grade-batch C parser: Enforce max nesting depth (<= 8), strict errno/ERANGE integer bounds, strict rejection of duplicate keys and trailing bytes, and compile labcheck_eval_worker with -fstack-protector-strong -D_FORTIFY_SOURCE=2.

Verifying Tests:

Run a dedicated ASAN + UBSan (-fsanitize=address,undefined) test suite feeding grade-batch malformed Stage-1 payloads: 10,000 nested [, truncated strings, invalid \uXXXX, embedded \0, INT64_MAX+1, invalid Base64, duplicate keys, and > 8 MiB payload -> must exit cleanly with non-zero status and zero sanitizer hits.

Batch test where a student program floods both stdout and stderr to output_limit_bytes on all 12 tests -> must complete within JSON caps and classify cleanly as OUTPUT_LIMIT_EXCEEDED, never infra_error.

B5. Remaining Cross-Test Contamination Channels & Denylist Environment Sanitization

Severity: MEDIUM-HIGH (Blocking)

Evidence:

Docker flags do not explicitly lock down /dev/shm (Docker mounts a writable 64 MiB 1777 tmpfs at /dev/shm by default, even with --read-only).

It is unverified whether per-test work/ directories are deleted immediately after each test (before Test i+1 starts as the same UID 10001), and whether the compiled binary's parent directory is owned by 0:0 (0755) rather than 10001.

Worker sanitizes the child environment via a denylist (unset LD_*) instead of a clean allowlist.

Impact:

Test 1 can write state to /dev/shm (or to an uncleaned work_test_1/), allowing Test 2 to read it (academic-integrity cheat: counting test index 1..N to hardcode answers) or fill 64 MiB of RAM bypassing /work limits.

If the compiled binary sits in a directory owned by 10001, UID 10001 can unlink() and replace a 0555 root-owned binary between tests.

Denylisting only LD_* leaves variables like GCONV_PATH, LOCPATH, MALLOC_TRACE, or container runtime vars exposed.

Exact Recommended Fix:

Add --tmpfs /dev/shm:ro,noexec,nosuid,nodev,size=0 (or disable /dev/shm write access) to docker run.

Delete (rm -rf) each test's work/ directory immediately after artifact collection and before launching the next test. Ensure /work/bin is 0755 root:root and /work/bin/submission is 0555 root:root.

Replace unset LD_* + execv() with execve() using a minimal static envp[] allowlist: PATH=/usr/bin:/bin, HOME=<test_work_dir>, TMPDIR=<test_work_dir>, LANG=C.UTF-8, LC_ALL=C.UTF-8.

Verifying Tests:

Hostile batch test: Test 1 attempts to create /dev/shm/x, /tmp/x, /work/x, ../prev/x, and unlink("/work/bin/submission") -> all must fail with EACCES/EROFS; Test 2 verifies /work contains no readable prior-test dir.

Inspect student /proc/self/environ -> must contain only the 5 allowlisted keys.

B6. labcheck-execd Broker Schema, Authorization, & Socket Framing Gaps

Severity: MEDIUM-HIGH (Blocking)

Evidence: Broker validates JSON via Python stdlib with a BoundedSemaphore(3), accepts limits and artifacts from client, and reads one <= 256 KiB JSON request per Unix socket connection.

Impact:

Python bool-is-int bug: isinstance(True, int) is True in Python; boolean values can pass integer type checks if type(x) is int is not used.

Duplicate JSON keys & NaN/Infinity: Default json.loads() silently overwrites duplicate keys and accepts non-standard NaN/Infinity.

Client-supplied limits in evaluate mode: Letting labcheck-web override limits/artifacts for official challenges widens blast radius if the web app has a bug or is compromised.

Slow-loris / semaphore starvation: If socket read/write has no strict timeout or if BoundedSemaphore(3) is acquired before finishing request read + schema validation, a stalled connection can wedge worker slots.

Exact Recommended Fix:

Enforce strict socket timeouts (settimeout(5.0) for read, settimeout(10.0) for write) and cap concurrent accepted connections (e.g., max 16 threads/connections waiting before fast-failing 503 Busy). Acquire BoundedSemaphore(3) only after complete read + schema validation, with a bounded acquire timeout (timeout=30s -> clean queue_full response).

Parse JSON with object_pairs_hook=reject_duplicate_keys and parse_constant=reject_nonstandard_floats; validate integers with type(v) is int (never isinstance(v, int)).

Reject \x00 in all strings; validate artifact filenames with strict regex ^[A-Za-z0-9._-]{1,64}$ (rejecting ., .., /, \).

In evaluate mode, have execd load authoritative limits, inputs, and declared artifacts directly from read-only data/challenges/.../meta.cfg on disk and reject client-supplied limits/artifacts overrides.

Verifying Tests:

Socket fuzz tests: duplicate keys, "timeout_ms": true, "timeout_ms": NaN, artifact "encrypted.txt\u0000.c", artifact "../encrypted.txt", slow-loris (send 10 bytes and hold 8s while firing a valid job on a second socket) -> slow client times out cleanly while valid job succeeds without blocking.

2. Optional / Non-Blocking Hardening Findings
O1. Narrow CAP_DAC_OVERRIDE Down to CAP_DAC_READ_SEARCH (or Remove Entirely)

Severity: Medium (Optional once B1 drops gcc to 10002, strongly recommended)

Evidence: CAP_DAC_OVERRIDE was added in Gate D Bug (4) only because root worker got EPERM entering student-owned 0700 workdir.

Impact: CAP_DAC_OVERRIDE grants arbitrary write/exec bypass across the container; worker only needs read/traverse access to collect artifacts and clean work/.

Exact Fix: Replace CAP_DAC_OVERRIDE with CAP_DAC_READ_SEARCH (read/search only) — or chown the test workdir back to 0:0 using CAP_CHOWN after reaping UID 10001 (then neither CAP_DAC_OVERRIDE nor CAP_DAC_READ_SEARCH is needed at all!). 

Verifying Test: EXP12-Q01 (encrypted.txt created with umask 0077 -> 0600 10001:10001) still passes end-to-end without CAP_DAC_OVERRIDE.

O2. Verify Saved UID/GID (getresuid/getresgid) and Clear Ambient Caps Explicitly

Severity: Low-Medium (Optional defense-in-depth)

Evidence: Drop sequence verifies getuid() / getgid() only, relying on kernel default drop of suid/sgid/CapAmb and Docker's --security-opt=no-new-privileges.

Exact Fix: Call prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0), prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0), and verify getresuid(&r, &e, &s) + getresgid(&rg, &eg, &sg) all equal target UID/GID (both 10002 for compiler and 10001 for student).

Verifying Test: Unit test checking Uid: 10001 10001 10001 10001, Gid: 10001 10001 10001 10001, CapAmb: 0, NoNewPrivs: 1 in /proc/self/status.

O3. Memory-Cap Resilience for Multi-Test Output Buffering in Worker

Severity: Low (Optional once B4 bounds output sizes)

Evidence: Worker runs in --memory=512m and aggregates results across up to 12 tests before emitting JSON.

Exact Fix: Once B4 caps output_limit_bytes <= 128 KiB, 12 tests worst-case is < 6 MiB RAM (safe inside 512m). Still confirm process_runner frees temporary buffers cleanly per test and execd enforces hard wall-clock kill (docker rm -f) if the container OOM-stalls.

Verifying Test: All-12-test stdout+stderr flood stays under < 100 MiB peak container RSS.

3. Direct Answers to Audit Questions 1–8
1 Drop sequence, caps, & gcc inheritance — setgroups -> setresgid -> setresuid ordering is right, but (a) gcc running as root with CAP_DAC_OVERRIDE is a Critical hole (B1: drop gcc to uid 10002 with zero caps and no /job read access), (b) check getresuid/getresgid + PR_SET_NO_NEW_PRIVS + PR_CAP_AMBIENT_CLEAR_ALL (O2), and (c) replace unset LD_* with an execve() allowlist (B5).
2 Supervision race & timed_out classification — Broken against thread bombs and setsid() escapes (B2). /proc/*/status misses pthread_create threads (sum Threads:), 5 ms can lose to exponential forks (poll 1–2 ms, bump --pids-limit to 512, or block fork/clone via seccomp in sandbox mode), and unconditional UID-10001 reap is mandatory after every test. Classifying supervision-kill as timed_out (or RUNTIME_ERROR) is acceptable for grading integrity because legitimate FE1VSEC1 C programs never fork—as long as it never produces ACCEPTED or infra_error.
3 Cross-test contamination in compile-once batch — Three gaps found (B2, B5): (a) setsid() orphan surviving exit(0), (b) default writable Docker /dev/shm (1777), and (c) verifying prior test work/ deletion + root-owned 0755 dir for /work/bin/submission. Also confirm err_pipe[1] has FD_CLOEXEC. SysV IPC (shmget) is a minor residual academic-integrity channel (same student's own run) acceptable if documented, or blockable via seccomp.
4 Broker schema & framing — Blocking gaps (B4, B6): type(v) is int (reject bool), reject duplicate JSON keys & NaN/Infinity, strict artifact regex + reject \x00, authoritative meta.cfg limits in evaluate mode, socket read/write timeouts before acquiring BoundedSemaphore(3), and align output_limit_bytes with 8 MiB/16 MiB caps.
5 grade-batch C JSON parser robustness — Blocking defense-in-depth fix (B4): Stage-1 output comes from an untrusted container; validate schema in Python (execd) first, enforce max nesting depth + ERANGE bounds in C, and run ASAN/UBSan malformed-JSON fuzz tests.
6 systrap in nested Hyper-V long-term — Approved. systrap (245–366 ms, 6.5 s for all 21 challenges) is far safer than runc without needing nested /dev/kvm. Never silently fall back to runc. Re-benchmark trigger: every Linux 7.x kernel update or runsc upgrade must re-pass the full hostile matrix + 21/21 batch under < 15 s wall / < 1000 ms p95 single-run.
7 Required additional hostile tests before public launch — Must add: #include "/job/inputs/02.in", .incbin "/job/inputs/02.in", #include "/dev/zero", pthread_create thread bomb, triple-fork bomb, setsid() survivor on exit(0), /dev/shm + binary-unlink probes, 10-client concurrent mixed hostile/benign saturation test, slow-loris + schema-fuzz socket tests, ASAN/UBSan grade-batch fuzz tests, and 20-request concurrent SQLite stress test.
8 DB concurrency (check_same_thread=False) — Require per-operation connections BEFORE M14 (B3). Shared connection with check_same_thread=False + BEGIN IMMEDIATE is unsafe under FastAPI's threadpool and async interleaving.

4. Prioritized Hardening Plan & Re-Review Gates

Gate D2 (Sandbox & Broker Fix — Lifts Execution Block):
1. Fix B1: Isolate gcc under uid/gid 10002, zero caps, isolated /work/compile, root-owned 0755 /work/bin + 0555 binary.
2. Fix B2: Sum Threads: in /proc supervisor (1–2 ms poll, --pids-limit=512), add unconditional UID-10001 kill(-1, SIGKILL) reap after every test, and optionally block fork/clone via seccomp in sandbox mode.
3. Fix B5 & O1/O2: Lock /dev/shm (ro,size=0), delete work/ between tests, switch to execve() env allowlist, verify getresuid/getresgid, remove CAP_DAC_OVERRIDE.
4. Fix B4 & B6: Tighten execd JSON/socket timeouts/schema, enforce meta.cfg limits in evaluate mode, align output caps, validate Stage-1 JSON in Python, harden & ASAN/UBSan-fuzz grade-batch.
Exit criteria: Existing 53/53 C tests + 21/21 (112/112) verify_challenges pass. Expanded hostile matrix (32+/32+, including #include/.incbin, thread bomb, setsid() survivor, /dev/shm, 10-job concurrent burst, slow-loris) passes 100% via real execd socket. ASAN/UBSan grade-batch fuzz suite passes with 0 errors. Zero leftover containers/job dirs.

Gate B2 (Portal DB & Concurrency Fix — Unblocks M14):
1. Fix B3: Replace shared check_same_thread=False connection with per-op isolation_level=None connections (WAL, FK=ON, busy_timeout=5000), short BEGIN IMMEDIATE transactions never spanning execd IPC, and per-user active-job lock.
Exit criteria: 20-request concurrent draft + submit pytest stress test passes with 0 SQLite errors and monotonic attempt_no. Verified cookie Secure toggle, CSRF, and XSS-safe rendering (textContent).

Gate M14 (Staging Readiness): Build admin console, persistent DB kill-switch, online SQLite .backup + verified restore drill, audit logging, and real VM load test (e.g., 20 simulated students browsing + 4 submitting concurrently).
Exit criteria: Restore drill verified; p95 submit latency and RAM/CPU headroom documented on 7.2 GiB / 6 vCPU VM; kill-switch blocks execution immediately and persists across reboot.

Gate M15 (Public Ingress via Cloudflare Tunnel): Configure Cloudflare Tunnel + HTTPS, flip COOKIE_SECURE=true, set LABCHECK_EXEC_MODE=execd, invite-only pilot cohort (5–10 students) before full class rollout.
Exit criteria: External HTTPS security headers, rate limits, auth-gated /api/*, and zero unauthenticated execution verified before sharing invites.

Submit the Gate D2 + Gate B2 patch diff and expanded hostile/concurrency test logs for re-review; once those pass, the BLOCK lifts cleanly for M14.
