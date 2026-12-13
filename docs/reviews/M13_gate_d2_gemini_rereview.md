# Release-Candidate Re-review — Gemini Technical LLM

- **Scope:** commits `b8d86a4..734f5b6` (Gate D2 + B2 + M14 A–D evidence summary)
- **Date:** 2026-12-13 · **Reviewer:** Gemini (`LabCheck Technicle LLM`)
- **Conversation:** https://gemini.google.com/app/f9e28e46167cf120
- **Verdict:** **APPROVE WITH CONDITIONS — BLOCK lifted for M15-A private staging deployment** (loopback/SSH-only, no Cloudflare Tunnel yet). M15-B gated on the §3 staging checks.
- **Capture method:** owner's logged-in Chrome (browse), full response extracted 2026-12-13.

---

Gemini said

VERDICT: APPROVE WITH CONDITIONS — BLOCK is LIFTED for M15-A private staging deployment (/opt/labcheck-portal as labcheck-web, LABCHECK_EXEC_MODE=execd, loopback/SSH-only, no Cloudflare Tunnel). M15-B (public tunnel / student pilot) remains gated until the live-staging checks in Section 3 pass.

Commits b8d86a4..734f5b6 close every Gate D2 blocker, add-on, and M14 functional/load gate with concrete runtime evidence. No further code blockers prevent moving off the dev harness into the real /opt + systemd + nginx + labcheck-execd private staging stack.

## 1. Per-Item Closure Status

| Item | Status | Audit Assessment & Residual Check |
|---|---|---|
| B3 (SQLite concurrency / Gate B2) | CLOSED (with 1 M15-A check) | Per-request connections (isolation_level=None), post-grading BEGIN IMMEDIATE, audit of no implicit tx across await, and the 20-request single-loop stress test (0 OperationalError/IntegrityError, contiguous attempt_no, restart persistence) close B3. M15-A check: Your multi-TestClient cross-loop deadlock proves the app relies on single-loop in-memory primitives (asyncio locks/rate-limiters)—hard-pin Uvicorn to --workers 1 in the systemd unit, and explicitly verify that one user firing 2+ concurrent submits is capped to 1 active job (409/429 or serialized) rather than consuming all 3 execd slots. |
| B4 Add-ons | CLOSED | Stage-1 stdout JSON now applies reject_duplicate_keys + parse_constant; EXP03-Q03 dual-stream 12-test flood stays at 2.07 MiB < 7.75 MiB and grades FAILED (OUTPUT_LIMIT_EXCEEDED), not INFRA_ERROR; docker kill mid-job recovers cleanly (503, no attempt row, no semaphore/container/dir leak). |
| B6 Run-Mode Bounds | CLOSED | meta.cfg bounds enforced for both run and evaluate modes (client can only lower numeric caps; exact artifact match); verified by schema_reject_limit_above_meta. |
| F1 (GCC Descendant Tree) | CLOSED | Driver, cc1, as, and collect2 verified uid/gid 10002, empty Groups, CapEff=0, NoNewPrivs=1; #include and .incbin fail Permission denied with zero leaked bytes. (With NoNewPrivs=1 and zero caps on collect2, ld cannot regain privileges.) |
| F2 (Stage-2 No-Exec) | CLOSED | strace -f -e execve,execveat proves exactly 1 execve (worker itself); malicious ELF artifact graded as raw bytes with zero execution and zero sanitizer hits. |
| F9 (Concurrent Fork Bombs / Shared UID 10001) | CLOSED | 3 concurrent fork bombs + benign job (sq=81) all contained in 1.7 s. Because each runsc container runs an independent gVisor sentry with its own virtual UID/process table and Docker per-container pids-512 cgroup, guest UID 10001 does not cross-starve RLIMIT_NPROC across containers—and your concurrent benign run proved it empirically. |
| M14-A (Differential + DEC-005) | CLOSED | 17 fixtures match C evaluator exactly; 21/21 (112/112) pass via web API. Adding -Werror=implicit-function-declaration cleanly eliminated the Ubuntu 24.04 (GCC 13) vs. 26.04 (GCC 14/15) compiler divergence without breaking 53/53 C tests or 21/21 references. |
| M14-B (EXP12 Artifact Races) | CLOSED | Directory, FIFO, and setsid replacer-race all rejected/failed cleanly behind the post-reap zero-task barrier. |
| M14-C (Admin, Auth, XSS, E2E) | CLOSED (Dev Harness) | Admin 403 matrix, invite lifecycle, session revocation, persistent kill-switch, CSRF, 429s, zero-innerHTML audit, single CodeMirror 6 bundle, and real-Chrome Playwright journey all pass. Must be smoke-reverified against the real Nginx + systemd deployment in M15-A. |
| M14-D (Load, Backup, Restart) | CLOSED (Component Level) | Readers@50 (283 ms p95), Editors@50 (665 ms p95), execd c3 (415 ms p50), burst10 (1.5 s), MemAvailable 6350 -> 6072 MiB with 0 swap, backup/restore integrity, and broker socket recreation all look healthy. Needs one combined live-stack soak through Nginx before M15-B. |

Deferred / Accepted Risks Carried Forward: O1 (CAP_DAC_OVERRIDE worker-only), deferred seccomp fork-block, C parser duplicate-key last-wins (reachable only in local_dev, which must be rejected/disabled in production), and dirfd walk remain acceptable as documented.

## 2. Verdict & M15-A Private Deployment Guardrails

BLOCK is lifted for M15-A private deployment. Proceed to deploy the release candidate into /opt/labcheck-portal as labcheck-web with LABCHECK_EXEC_MODE=execd behind Nginx on 127.0.0.1 (accessed only via SSH port-forwarding). Do not install or start cloudflared yet.

Enforce these structural rules during M15-A installation:

Split read-only code from writable state: Keep /opt/labcheck-portal (and data/challenges/) owned by root:labcheck-web (0750/0640, read-only to labcheck-web). Place the SQLite DB + WAL/SHM files in a dedicated /var/lib/labcheck-portal/ (0750 labcheck-web:labcheck-web), and secrets/env file in /etc/labcheck/portal.env (0640 root:labcheck-web).

Harden the labcheck-portal.service systemd unit: Pin --workers 1, bind 127.0.0.1:8000, set User=labcheck-web, Group=labcheck-web, NoNewPrivs=yes, PrivateTmp=yes, ProtectSystem=strict, ProtectHome=yes, ReadWritePaths=/var/lib/labcheck-portal, and lock LABCHECK_EXEC_MODE=execd (verify local_dev is not enabled).

Retain least privilege: Re-verify after deployment that labcheck-web has zero sudo rights, cannot read /var/lib/labcheck-execd or /var/run/docker.sock, and can access only /run/labcheck-execd/execd.sock (0660 root:labcheck-web).

Clean production DB: Initialize a fresh production SQLite DB (do not copy dev/test DBs containing test accounts or invites) and bootstrap the single admin account via CLI.

## 3. Required Conditions Before M15-B (Public Tunnel & Pilot Gate)

Before starting Cloudflare Tunnel or issuing any student invite, submit a short M15-A Staging Verification Packet proving all 7 items below against the live /opt + systemd + nginx + execd stack:

1. **Real Client IP & Proxy Rate-Limit Integrity (Critical for Cloudflare Tunnel):** Behind Nginx + cloudflared, every connection hits FastAPI from 127.0.0.1. Prove how FastAPI resolves client IP for login/exec rate limits: Nginx must strip/overwrite client-supplied X-Forwarded-For and pass only the trusted upstream peer (or CF-Connecting-IP once behind Cloudflare, never trusting spoofed client headers). Required proofs: (a) Two simulated distinct IPs do not share a single 127.0.0.1 rate-limit bucket (one abusive student cannot 429 the whole class); (b) spoofing X-Forwarded-For: 1.2.3.4 directly against Nginx does not bypass login 429 limits.
2. **Nginx Timeouts, Payload Caps, & Security Headers:** Verify client_max_body_size 256k and proxy_read_timeout >= 95s (must exceed execd 30s queue wait + 60s max wall time, otherwise Nginx throws 504 while a queued submission is still legitimately running). Verify live response headers from Nginx include strict Content-Security-Policy (self-only scripts/styles since CodeMirror is bundled locally—zero CDN calls, no unsafe-inline scripts), X-Content-Type-Options: nosniff, X-Frame-Options: DENY, Referrer-Policy: same-origin, and (once HTTPS/tunnel is active) Strict-Transport-Security + COOKIE_SECURE=true. Verify POST /api/* rejects cross-origin Origin/Referer and missing/invalid CSRF tokens through live Nginx.
3. **Same-User Concurrency & Live-Stack Mixed Soak:** Same-user double-submit proof: Fire 5 simultaneous POST /submit requests from the same student session against live Nginx -> verify max 1 active execution per user (excess rejected cleanly with 409/429 or serialized) and zero slot starvation for other users. Combined live-stack soak (2–3 minutes): Run 20 simulated students browsing/autosaving + 4 concurrent students submitting + 1 hostile fork/flood job simultaneously through real Nginx -> systemd portal -> execd -> runsc. Record p50/p95 latency, 5xx count (must be 0), open FDs on portal and execd (no monotonic growth), peak VM RSS/swap, and confirm 0 orphaned runsc containers or /var/lib/labcheck-execd job dirs afterward.
4. **Live Playwright E2E + Kill-Switch Smoke Through Nginx:** Re-run the Playwright real-Chrome journey (register via invite -> autosave -> Run -> Submit ACCEPTED -> EXP12 encrypted.txt preview -> reload -> logout -> 401 on /api/*) against the live Nginx endpoint (0 console errors, 0 failed asset loads). Toggle the admin kill-switch via live UI, confirm Run/Submit return 503 while editing/autosaving still works, restart labcheck-portal.service, and confirm the kill-switch stays active.
5. **Automated Backup Timer + Live Restore Drill + Disk Guard:** Install a systemd timer running online SQLite .backup on /var/lib/labcheck-portal/labcheck.db (e.g., every 6 hours + retention pruning, e.g., keep 14 days so the 28 GiB root LV cannot fill up). Trigger the actual timer once, verify PRAGMA integrity_check = ok on the backup file, restore it into a staging path, and confirm identical table counts. Also verify journald log size cap (SystemMaxUse=500M) and docker system df overhead stay bounded.
6. **Full VM Reboot Persistence Drill:** Reboot labcheck-server and verify without manual intervention: apport.service is inactive, /proc/sys/kernel/core_pattern is core, docker, labcheck-execd, labcheck-portal, and nginx are active (running), /run/labcheck-execd/execd.sock exists with 0660 root:labcheck-web, and a live API submit passes ACCEPTED.
7. **M15-B Controlled Pilot Rollout Rule (Once 1–6 Pass):** Bind cloudflared strictly to http://127.0.0.1:<nginx-port> (never directly to Uvicorn :8000), flip COOKIE_SECURE=true, verify /api/* is 401 unauthenticated from the public hostname, and run an invite-only pilot (5–10 classmates) for 24–48 hours while monitoring execd error rates, queue depth, and VM memory before sharing cohort-wide invites.

Once M15-A is deployed privately and checks 1–6 pass, bring back the staging verification log for the quick final sign-off to turn on the Cloudflare Tunnel (M15-B).
