# Gate D2 Re-review — Gemini Technical LLM

- **Gate:** D2 re-review of commit `95b13fc` (packet in `M13_gate_d2_review_request` message + `docs/reports/2026-12-13_gate_d2_hardening.md`)
- **Date:** 2026-12-13 · **Reviewer:** Gemini (`LabCheck Technicle LLM`)
- **Conversation:** https://gemini.google.com/app/f9e28e46167cf120
- **Verdict:** **APPROVE WITH CONDITIONS — BLOCK lifted for M14 staging work** (keep `LABCHECK_EXEC_MODE=disabled`, non-public until M14/M15 exit gates pass)
- **Capture method:** owner's logged-in Chrome (browse), full response extracted 2026-12-13.

---

Gemini said

VERDICT: APPROVE WITH CONDITIONS — BLOCK is LIFTED for M14 staging work (keep LABCHECK_EXEC_MODE=disabled and non-public until M14/M15 exit gates pass).

Commit 95b13fc closes all five execution-plane and broker blockers (B1, B2, B4, B5, B6) with strong pre/post reproduction and live-socket hostile evidence (42/42 hostile probes, 21/21 / 112/112 sandbox parity in 6.4 s, ASAN+UBSan 12/12, Stage-2 single-execve proof). The remaining open proof (B3 concurrent SQLite stress test + transaction-boundary verification) does not block starting M14 implementation, provided it is closed as the first gate inside M14 before any staging/load testing or M15 public exposure.

## 1. Per-Finding Disposition (B1–B6, O1–O3)

| ID | Status | Technical Review & Residual Notes |
|---|---|---|
| B1 | CLOSED | Strong fix. Dropping GCC to dedicated 10002:10002 with zero caps, NoNewPrivs=1, /work/compile (0700) isolation, lstat-verified move to root-owned /work/bin (0755 / 0555), and pre/post proofs for #include "/job/inputs/02.in", .incbin, and #include "/dev/zero" closes the critical leak. (Minor tuning note: if a multi-process gcc -pipe compile ever trips cgroup OOM at 512m, lowering compiler RLIMIT_AS to 384 MiB gives extra headroom since normal compiles already passed at 256 MiB.) |
| B2 | CLOSED | Summing Threads: from /proc/<pid>/status at 2 ms poll with --pids-limit=512 plus the unconditional UID-10001 kill(-1, SIGKILL) reap and zero-task verification before artifact capture cleanly closes both the pthread_create bypass and the setsid() survivor bug (0/8 vs. 7/8 pre-fix). |
| B3 | OPEN (Gate B2 Proof Pending) | The per-request get_db (yield+close) architecture resolves the global shared connection defect, and awaiting grading before BEGIN IMMEDIATE matches the prescribed two-step flow. Still unverified: (1) confirm isolation_level=None (or zero open implicit write transactions from auth/rate-limit/draft writes held across await execd), and (2) run and pass the 20-request concurrent draft+submit stress test (currently only 4/4 pytest exists). |
| B4 | CLOSED | Python-side schema/Base64/size validation in execd, 8 MiB - 256 KiB cap alignment, C depth guard (<= 8) + trailing-data rejection, ASAN+UBSan 12/12 fuzz pass, and strace Stage-2 single-execve proof satisfy the blocker. (Two small proofs to fold into M14: confirm reject_duplicate_keys is also applied when execd parses Stage-1 stdout JSON, and run one dual-stream stdout+stderr flood across all tests of the largest challenge bundle to verify it stays under the 7.75 MiB cap.) |
| B5 | CLOSED | --tmpfs /dev/shm:ro,noexec,nosuid,nodev,size=1m (good catch avoiding Linux tmpfs size=0 unlimited semantics), root-owned /work/bin with failing unlink/append probes, per-test work/ deletion + UID reap, and execve 5-key allowlist (env_count=5, env_dirty=0) close all identified cross-test channels. |
| B6 | CLOSED | Explicit type(v) is int, duplicate-key/NaN/Infinity/NUL rejection, flat artifact regex ^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$, authoritative meta.cfg bounds, 5s/10s socket timeouts, connection cap 16, and post-validation semaphore with 30s acquire timeout + slow-loris pass close the broker gaps. (Verify run mode enforces the same meta.cfg or strict global upper bounds as evaluate mode.) |
| O1 | ACCEPTED RISK | Counter-argument accepted. Deleting student-created nested 0000 dirs inside /work legitimately requires CAP_DAC_OVERRIDE on the container worker unless you pay extra recursive-chmod complexity, and both 10002 and 10001 are verified CapEff/Prm/Inh/Amb=0 inside an ephemeral runsc container. Document this rationale in ARCHITECTURE.md / security notes. |
| O2 | CLOSED | getresuid/getresgid all-equal verification, PR_CAP_AMBIENT_CLEAR_ALL, and PR_SET_NO_NEW_PRIVS verified on both drops. |
| O3 | CLOSED | Worker RAM overhead is bounded by the B4 caps inside --memory=512m. |

## 2. Assessment of Deferred Items

Seccomp fork/clone block — Deferral Accepted: With runsc (systrap), Threads:-aware 2 ms supervision, RLIMIT_NPROC=32, --pids-limit=512, and unconditional 10001 reap, all fork/thread/setsid probes are contained. Only revisit if M14 chaos testing shows an extreme fork bomb still killing the runsc sentry.

dirfd (openat) artifact walk — Deferral Accepted: Running the unconditional UID-10001 reap + zero-task verification before artifact capture eliminates any live racer for a TOCTOU symlink swap; lstat + O_NOFOLLOW + fstat dev/ino verification + FIFO probe passing is sufficient.

C parser duplicate-key last-wins — Deferral Accepted with 1 Check: Safe on the production path only if execd's Stage-1 stdout JSON parser also uses object_pairs_hook=reject_duplicate_keys (confirm this in M14).

## 3. Conditions & Exact Missing Proofs

Required Early in M14 (Before Staging / Load Testing — Gate B2):
- Close B3 completely: Inspect/confirm get_db uses isolation_level=None (or prove via code audit that no write query—session touch, rate-limit table, draft upsert—opens an implicit transaction on the same connection prior to await execd). Add and pass a 20-request concurrent draft + submit pytest stress test (mixing same-user double-submits and multi-user drafts/submits) asserting zero sqlite3.OperationalError / IntegrityError, strict monotonic attempt_no, and zero lost writes.
- Two lightweight D2 verification add-ons: Confirm execd applies reject_duplicate_keys when parsing Stage-1 worker stdout JSON (not just incoming client requests) and enforces upper bounds in run mode. Run one multi-test dual-stream flood (program fills both stdout and stderr to output_limit_bytes on every test of the largest challenge bundle) -> must classify cleanly as OUTPUT_LIMIT_EXCEEDED, never INFRA_ERROR / truncated stdout.
- Add one sentry-death / worker-crash recovery check (e.g., simulate worker_exit=2 or docker kill mid-job) verifying execd returns a clean INFRA_ERROR without decrementing/leaking the semaphore, leaving containers/job dirs behind, or recording a penalized student attempt.

Required Before M15 / Public Execution (LABCHECK_EXEC_MODE=execd):
- Portal security & UI integration suite: Expand beyond 4/4 pytest to cover invite redemption/revocation, RBAC (student blocked from /api/admin/*), CSRF rejection, login/execution rate limits, persistent DB execution kill-switch surviving restart, XSS-safe rendering of <script> echoed inside GCC diagnostics / stdout, and EXP12-Q01 encrypted.txt preview.
- Backup & restore drill: Execute an online SQLite .backup snapshot and verify a clean restore onto a fresh DB path with intact users, drafts, attempts, and audit_logs.
- Real VM capacity benchmark: Simulate 20 concurrent browsing/editing users + 4 concurrent submissions on labcheck-server (6 vCPU, 7.2 GiB RAM); record p50/p95 submit latency, queue wait time, peak VM RSS, and verify zero OOM kills or leftover runsc containers.
- M15 ingress flip: Configure Cloudflare Tunnel + HTTPS, set COOKIE_SECURE=true, keep LABCHECK_EXEC_MODE=execd gated behind invite-only pilot accounts (5–10 students) before opening to the full cohort.

Proceed to M14 now, closing B3 and the three small D2 verification add-ons as your first M14 commit.
