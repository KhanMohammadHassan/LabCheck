# Gate B/C/D Review Disposition & Plan

**Date:** 2026-12-13 · **Commit reviewed:** `b8d86a4` · **Packet:** `M13_gate_d_review_request.md`
**Reviews:** ChatGPT `M13_gate_d_chatgpt_review.md` (**APPROVE WITH CONDITIONS**);
Gemini `M13_gate_d_gemini_review.md` (**BLOCK**, B1–B6). Both obtained via the
owner's logged-in Chrome in the existing chats. Where they overlap, the
stricter reading wins. **Production execution remains disabled** until
Gate D2 exits and re-review passes (Gemini BLOCK governs over ChatGPT
"proceed M14" — M14 product work may proceed in parallel, public execution may not).

## Verification performed before disposition (evidence over claims)

- **B1 reproduced live:** evaluate-mode source `#include "/job/inputs/03.in"`
  (EXP02-Q01, content `6.0 75 1 1`) → compile diagnostics contained the
  hidden input verbatim. Compiler-as-root exfiltration is real today.
- **B2 setsid reproduced live:** marker created on test 1 was seen by tests
  2–8 (`SURVIVOR_MARKER_SEEN` ×7) via `/dev/shm` + setsid survivor.
- **B2 thread bomb:** contained by deadline kill this run (`timed_out`,
  signal 9, broker alive) — supervision blindness is real by code reading
  (`/proc/<pid>/status` is per-TGID; Threads field not summed), crash is race-dependent.
- **B3 partially rejected:** `get_db` (main.py) creates a **per-request**
  connection (yield + close); submit allocates `attempt_no` in a short
  `BEGIN IMMEDIATE` **after** the awaited grading call (main.py submit
  handler) — exactly Gemini's prescribed flow. No global shared connection.
  Residual: `check_same_thread=False` remains (needed: sync dependency
  threadpool vs event-loop use of the per-request conn) → proof by stress test.
- **B6 bool check already present:** `_require_int` rejects `bool` before
  `int`. Duplicate-key/NaN acceptance is real (default `json.loads`).
- **F4 swap already explicit:** `--memory-swap=512m` is in execd argv
  (packet summary omitted it); tmpfs sizes are set, `nr_inodes` is not.
- **F6 artifact capture** already does parent lstat-walk + final
  `lstat` + `open(O_NOFOLLOW)` + `fstat` dev/ino match at `output_limit`
  bound; FIFO is rejected pre-open (non-blocking). Dirfd walk is the remaining hardening.

Probe script: `execd/tests/probes_b1_b2.py` (pre-fix reproduction; rerun after D2 must show leak absent / no survivor).

## Disposition by finding

| ID | Finding (source) | Sev | Disposition | Required action → gate |
|---|---|---|---|---|
| B1/F1 | GCC as container-root + caps reads `/job/inputs/*` (#include/.incbin leak, verified) | Critical | **Accept** | D2: compiler uid/gid **10002**, zero caps, prctl NO_NEW_PRIVS, clean env; copy source to `/work/compile` (0700 10002); worker lstat-verifies output → root-owned `/work/bin` (0755) binary 0555; delete compile dir before tests. Tests: include/incbin probes leak 0 bytes, `/dev/zero` clean fail, gcc `/proc/self/status` Uid 10002 CapEff 0. |
| B2/F8 | Thread-bomb supervision blindness + setsid cross-test survivors (verified) | High | **Accept** | D2: sum `Threads:` in supervisor, poll 1–2 ms, pids-limit 512; **unconditional UID-10001 reap after every test** (helper drops to 10001, `kill(-1,SIGKILL)`, verify zero `/proc` 10001 tasks before next test; reap before artifact capture); concurrent hostile×3+benign test. Seccomp fork-block deferred (glibc clone users; revisit if races persist). |
| B3/F11 | SQLite shared-conn hazard as stated | High | **Partially rejected** (per-request conn + post-await tx verified) | Gate B2: 20-request concurrent draft/submit stress test must show 0 SQLite errors, contiguous attempt_no; fix only on failure. Document thread-affinity rationale for `check_same_thread=False`. |
| B4/F7 | grade-batch parser surface + 8/16 MiB cap mismatch at 1 MiB limits | High | **Accept** | D2: execd caps `output_limit ≤128 KiB`, artifact ≤64 KiB, invariant `tests*(2+artifacts)*max*4/3+256KiB ≤ caps`; Python-side Stage-1 schema/Base64 validation in execd before forwarding; C parser depth/ERANGE/dup-key bounds; ASAN+UBSan fuzz suite (malformed payloads, 0 sanitizer hits); all-tests-flood classification test. |
| B5 | `/dev/shm` writable stash, env denylist, binary dir ownership | Med-High | **Accept** (work-dir per-test deletion already in process_runner; binary dir becomes root-owned under B1 fix) | D2: `--tmpfs /dev/shm:ro,noexec,nosuid,nodev` (size per live test), `execve` env **allowlist** (PATH/HOME/TMPDIR/LANG/LC_ALL) for dropped processes, hostile shm/unlink/environ probes. |
| B6 | Broker schema: dup keys, NaN, NUL, artifact regex, client limits, slow-loris | Med-High | **Accept**, except bool-int already handled (cite `_require_int`) | D2: `object_pairs_hook` dup-reject + `parse_constant` reject; `\x00` reject; flat artifact regex `^[A-Za-z0-9._-]{1,64}$`; authoritative limits/artifacts loaded by execd from `meta.cfg` (client values rejected on mismatch); read timeout 5 s/write 10 s; connection cap 16 acquired at handler start; exec semaphore after validation (already), acquire timeout 30 s. Socket-fuzz + slow-loris tests. |
| F2 | Stage-2 no-execution proof missing | High | **Accept** (evidence) | D2: call-graph audit note + `strace -f -e execve` run of grade-batch showing zero student-binary execs; malicious-artifact-as-data test; keep in CI evidence. |
| F3/O2 | Cap-drop proof incomplete (CapEff only) | High/Low-Med | **Accept** | D2: record Uid/Gid/Groups/CapInh/Prm/Eff/Bnd/Amb/NoNewPrivs/Seccomp for gcc **and** student probes; `getresuid/getresgid` verify all-equal; `PR_CAP_AMBIENT_CLEAR_ALL` + `PR_SET_NO_NEW_PRIVS`; setuid(0)/setuid-binary attempts must fail. |
| F4 | Resource boundary explicitness (swap/tmpfs inodes) | High | **Partially satisfied** (swap+size already set) | D2: add `nr_inodes` to tmpfs mounts; evidence via `docker inspect` + cgroup reads; tmpfs-fill/file-count probes. |
| F5 | Differential grading parity (negative cases) | High | **Accept** | M14-A/Gate E: fixture suite (wrong answer, whitespace, float in/out tolerance, compile warn/error, signal, timeout, overflow, NUL/invalid-UTF8, artifact missing/wrong/oversized, SIGXFSZ) old-evaluator vs web pipeline; machine-readable report; infra_error never recorded as student failure. |
| F6 | EXP12 artifact race-safe open + FIFO/trailing-NL tests | High | **Partially satisfied** (see verification above) | D2/M14-B: dirfd+openat walk hardening (after B2 reap ordering), FIFO/dir/oversized/trailing-newline matrix tests. |
| F9 | Traceability matrix + Playwright E2E (4 tests insufficient) | High | **Accept** | M14: PRODUCT_SPEC criterion→component→test matrix; Playwright journeys (invite→login→dashboard→workspace→run→submit→history→admin) run from dev machine against tunnel; backend tests stay smoke. |
| F10 | XSS-safe rendering proof | High | **Accept** | M14-C: audit all rendering paths (diagnostics/stdout/stderr/artifact/titles/names/audit metadata) for textContent/escaping; payload tests (`<script>`, handlers, SVG) in student+admin views with browser assertions. |
| F12 | Admin boundary tests | High | **Accept** | M14-C: /api/admin/* role matrix, invite lifecycle, disable+revoke, kill-switch persistence across restart, audit records, export excludes hashes/tokens. |
| F13 | Beginner usability acceptance | Medium | **Accept** | M14 quality gate: 1024px + 375px checks, keyboard/focus/labels/error announcements; plain-language failure explanations verified. |
| O1 | Narrow/remove CAP_DAC_OVERRIDE | Medium | **Accept to evaluate in D2** | Try chown-back-to-root post-reap + artifact chown-before-read, drop DAC_OVERRIDE (fallback CAP_DAC_READ_SEARCH); EXP12 + hostile must stay green. |
| O3 | Worker memory buffering | Low | **Accept via B4** | Bounded by B4 caps; flood RSS spot-check in D2 evidence. |

## Merged plan & gates

1. **Gate D2 — Sandbox & broker hardening (lifts Gemini BLOCK; ChatGPT F1–F4, F6–F8).**
   B1 compiler isolation, B2 reap+thread counting, B4 caps/parser/ASAN,
   B5 shm/env, B6 schema/timeouts/meta-limits, F2 no-exec proof, F3 cap
   records, F4 inspect evidence, F6 dirfd hardening.
   Exit: 53/53 + 21/21 + pytest green; hostile suite expanded (include/
   incbin leak=0, thread bomb, setsid survivor=0, shm write fail,
   concurrent burst, slow-loris, schema fuzz) 100% via real socket;
   ASAN/UBSan fuzz clean; zero leftovers. **Then re-review diff+logs in both chats.**
2. **Gate B2 — DB/concurrency proof (F10/F11/B3-residual).**
   20-request concurrent stress; XSS payload tests; fix only on failure.
3. **M14-A** Generalize all 21 via web E2E + differential parity report (F5, Gate E).
   **M14-B** EXP12 complete + artifact matrix (F6).
   **M14-C** Admin/RBAC/audit/kill-switch/isolation/XSS complete (F10–F12) + traceability matrix & Playwright (F9).
   **M14-D** Load (staged 10→25→50 readers, exec 1→2→3, record p50/p95/p99),
   backup/restore drill, recovery — capacity claims only from measurements (F13 usability checks here).
4. **M15-A** Deterministic portal deployment to `/opt` (`LABCHECK_EXEC_MODE=execd`),
   systemd hardening, rollback drill. **M15-B** HTTPS/Cloudflare, `COOKIE_SECURE=true`,
   headers/rate-limits, origin-exposure proof. **M15-C** Invite-only pilot
   cohort (5–10) with monitoring + emergency kill-switch; owner sign-off to widen.

Until D2 exit + re-review: `LABCHECK_EXEC_MODE` stays `disabled`, no public ingress.

## Gate D2 re-review outcome (2026-12-13)

Both reviewers re-reviewed commit `95b13fc` in the existing chats:
- **Gemini (Technical LLM): APPROVE WITH CONDITIONS — BLOCK lifted for M14**
  staging work, execution still disabled/non-public. B1/B2/B4/B5/B6 CLOSED,
  O1 accepted-risk (document rationale), O2/O3 closed. B3 remains OPEN as
  Gate B2 proof (isolation_level=None already in code — connect_db uses
  `isolation_level=None`; stress test still required) plus three small
  add-ons: dup-key reject also on execd Stage-1 parse, run-mode meta bounds
  confirm (already enforced for both modes), dual-stream flood on largest
  bundle, and a sentry-death recovery check. Records:
  `M13_gate_d2_gemini_rereview.md`.
- **ChatGPT: APPROVE WITH CONDITIONS — proceed to M14.** F3/F4 closed;
  F1 conditional (compiler *descendant-tree* credential evidence),
  F2 conditional (execveat trace + malicious-artifact-as-data test);
  F5/F7 mandatory M14; F6 deferral accepted conditional on reap-barrier
  race tests; F8 substantially addressed (stress matrix in M14); new
  **F9: per-job RLIMIT_NPROC isolation proof** (shared host UID 10001
  across containers) added to M14, mandatory before public execution.
  Records: `M13_gate_d2_chatgpt_rereview.md`.

Merged M14 entry order: Gate B2 proof (B3 stress + transaction audit +
the three small D2 add-ons) → M14-A generalization/differential parity →
M14-B EXP12/artifact → M14-C admin/security/XSS/traceability/Playwright →
M14-D load/recovery/backup-restore → re-review release candidate → M15.

## Gate B2 outcome (2026-12-13, implemented)

B3 proof **passed**: single-loop concurrent stress (5 users × draft
version chains + 6 racing submits) — zero sqlite errors/5xx, contiguous
per-user `attempt_no`, no lost drafts, restart persistence
(`portal/tests/test_gate_b2_concurrency.py`, pytest 5/5). Dup-key
rejection now also applies to execd's Stage-1 parse; run-mode meta
bounds confirmed enforced; dual-stream flood on EXP03-Q03 (12 tests)
classifies `OUTPUT_LIMIT_EXCEEDED` per test (grade `FAILED`, never
`INFRA_ERROR`, Stage-1 ≈2.07 MiB < cap); docker-kill mid-job recovers
cleanly with broker alive and no leftovers. Evidence:
`docs/reports/2026-12-13_gate_b2.md`. Remaining carried items: F1
compiler-descendant tree proof, F2 execveat + malicious-artifact tests,
F5/F7 suites, F9 NPROC isolation — all M14-assigned above.

## M14-A/B outcome (2026-12-13, implemented)

F5 closed (17 differential fixtures baseline≡API + all-21 API
generalization, `docs/reports/2026-12-13_m14a.md`). F6 closed on
evidence: EXP12 matrix incl. FIFO/dir/replacer-race (reap-before-capture
barrier holds: grade FAILED cleanly, no live racer at capture);
dirfd walk remains optional hardening. GCC implicit-declaration
divergence resolved by DEC-005 (student profile now
`-Werror=implicit-function-declaration` everywhere; 21/21 references
and all suites green). Evidence: `docs/reports/2026-12-13_m14b.md`.
Carried to M14-C/D: F1 descendant-tree proof, F2 execveat +
malicious-artifact test, F7 boundary matrix completion, F9
per-job NPROC isolation proof.

## M14-C outcome (2026-12-13, implemented)

F1 descendant-tree proof done (driver+cc1+as+collect2 at uid 10002,
caps 0 — `probes_gcc_status.sh`). F2 done (`execve,execveat` trace =
1 execve total; malicious ELF artifact graded FAILED as data).
F9 done (3 concurrent fork bombs + benign contained; shared-UID
policy documented in `docs/TRACEABILITY.md`). Admin/security suite
green (403 matrix, invite lifecycle, disable revocation, kill-switch
persistence, CSRF, login/exec rate limits, isolation, XSS transport +
zero-innerHTML audit assertion). Playwright journey ALL PASS in real
Chrome (register→dashboard→workspace→autosave→Run→Submit ACCEPTED→
history→reload-restore→logout), zero console errors — found & fixed
three frontend bugs (CodeMirror dual-bundle duplication →
single esbuild bundle + detached-construction fallback logic;
invalid username `pattern` regex under Chrome v-mode; missing
favicon). Evidence: `docs/reports/2026-12-13_m14c.md`,
`docs/TRACEABILITY.md`. Remaining carried: F7 boundary-matrix
completion (partially covered), M14-D load/backup/restore, then
release-candidate re-review. Execution remains disabled.

## M14-D outcome (2026-12-13, implemented)

Staged load measured (`execd/tests/load_m14d.py`): readers@50 p95
283 ms zero errors; editors@50 zero errors with SQLite single-writer
tail (p95 665 ms at artificial peak); execd 3-way sandbox submits
p50 415 ms and 10-burst drains in 1.5 s, zero errors/leftovers;
memory stable, no swap growth. Backup→restore drill verified
(integrity ok, counts identical through a fresh app instance);
broker restart recovery verified (socket recreated, parity 21/21
post-restart). Evidence: `docs/reports/2026-12-13_m14d.md`.
M14 is functionally complete pending release-candidate re-review
in both chats; F7 remainder + traceability partials are tracked
in `docs/TRACEABILITY.md` for M15.

## Release-candidate re-review outcome (2026-12-13)

- **Gemini: APPROVE WITH CONDITIONS — BLOCK lifted for M15-A private
  staging** (`M13_gate_d2_gemini_rereview.md`). B1/B2/B4/B5/B6, F1, F2,
  F9, M14-A/B/C/D closed; B3 closed with one M15-A check (pin
  `--workers 1`, verify same-user concurrent submits \(\le\)1 active).
  M15-A guardrails: split code vs writable state
  (`/var/lib/labcheck-portal/`, `/etc/labcheck/portal.env`),
  hardened unit (`ProtectSystem=strict`, `ReadWritePaths`, execd locked),
  fresh prod DB + CLI admin bootstrap. Seven M15-B staging checks
  (proxy IP/rate-limit integrity, nginx timeouts/caps/headers,
  same-user concurrency + mixed soak, live Playwright + kill-switch,
  backup timer + restore drill, full reboot persistence, pilot rule)
  gate any tunnel.
- **ChatGPT: APPROVE WITH CONDITIONS** (`M13_gate_d2_chatgpt_rereview.md`).
  M14 conditional closure (F7 completion, admin/Load-Code/filter browser
  tests, deployed-stack load, sync-submit recovery proof, COMPILE_ERROR
  representation, switcher/password-recovery/export dispositions);
  **M15-A approved with safeguards** (skeleton backup outside deploy dir,
  releases/ + current symlink + shared state, kill-switch verified
  across restart without relying on env alone, private SSH only);
  M15-B not approved (Cloudflare Access **before** tunnel route,
  execution separately gated on F1–F9 closure evidence).

Merged next step: M15-A private deployment of `734f5b6` under those
guardrails, execution disabled, then the seven staging checks bringing
the verification packet back for M15-B sign-off. Full-stack load and
admin/filter/Load-Code browser verification move into M15-A staging
(per both reviewers) rather than blocking it.

## M15-A outcome (2026-12-13, deployed privately)

Deployed per merged guardrails: skeleton preserved (backup copy +
moved-aside dir), versioned release + `current`, DB in
`/var/lib/labcheck-portal`, env in `/etc/labcheck/portal.env`
(exec-locked `execd`), hardened unit (`--workers 1`, ProtectSystem=strict),
nginx timeouts/headers/CSP-interim. Staging verification ALL PASS on the
live stack (`portal/e2e/verify_staging.py`): kill-switch OFF by DB
default, real sandbox submits ACCEPTED only while toggled for the test
and OFF again after, same-user concurrency serialized, restart
persistence, least-privilege (no sudo/docker). Rollback drill executed
(skeleton restored healthy → redeployed). Browser smoke through nginx
confirmed prod-DB draft restore. **Execution remains disabled; no tunnel.**
Evidence: `docs/reports/2026-12-13_m15a.md`. Remaining M15-B staging
packet items 1–6 (Gemini) are tracked there — next step is that packet,
then Access-first tunnel + pilot.

## M15-B staging packet outcome (2026-12-13, implemented)

All six checks pass on the live stack (evidence:
`docs/reports/2026-12-13_m15b_staging_packet.md`): (1) proxy-IP buckets
via nginx-overwritten X-Real-IP with live rotating-spoof proof;
(2) nginx loopback-only bind, 120 s timeouts, strict CSP
(`script-src 'self'`, no unsafe-inline after template externalization;
style unsafe-inline retained for CodeMirror), HSTS;
(3) same-user busy remapped 503→**409** + limiter sweep, mixed soak
zero 5xx/leftovers with FDs flat; (4) Playwright journey + admin
kill-switch UI through deployed nginx/tunnel, 0 console errors
(found/fixed: CodeMirror dual-bundle duplication, Chrome v-mode
pattern regex, favicon); (5) backup timer fired, integrity+counts
verified on restore, journald 500M cap; (6) real VM reboot during
session: all services autostarted unaided, socket perms correct,
live submit ACCEPTED (toggled for check), execution OFF after.
Sent for final sign-off in both chats; tunnel creation itself needs
the owner's Cloudflare account/domain (Access-first per both reviewers).

## M15-B Step-1 sign-off outcome (2026-12-13)

Both reviewers **APPROVE Step 1** (records: `M15B_signoff_chatgpt.md`,
`M15B_signoff_gemini.md`): create Cloudflare Access FIRST (self-hosted,
owner-email-only, default-deny, MFA, short session), then tunnel route
to `http://127.0.0.1:80` with Protect-with-Access/JWT validation,
`COOKIE_SECURE=true`, execution STILL DISABLED. ChatGPT notes the
unauthenticated-browser test expects a 302 to Access login (pass),
not necessarily 401. Gemini holds pilot execution until 4 pre-pilot
proofs: live two-IP rate-limit separation through the tunnel, strict
CSP already in place (script-src), 409 same-user lock (done pre-tunnel),
HTTPS ingress checks (Secure cookie, paused 503s, Playwright over
https) + cloudflared restart persistence + Access permanently on
/admin* during pilot. Tunnel creation requires the owner's Cloudflare
account/domain and an interactive `cloudflared login` authorization —
the one remaining owner-action step before execution enable.
