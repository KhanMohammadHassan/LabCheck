# M15-B Staging Packet — Checks 1–6 Evidence (for final sign-off)

**Date:** 2026-12-13 · **Stack:** nginx → systemd portal (`labcheck-web`,
`exec_mode=execd`) → `labcheck-execd` → runsc sandbox, release `734f5b6`
deployed at `8d4d196` tree (see M15-A report). Execution **disabled** in
prod DB except during explicitly toggled test windows (always restored).

## 1. Real client IP & rate-limit integrity ✅
- Code: `_client_ip()` trusts `X-Real-IP` only from loopback/testclient
  peers; nginx overwrites `X-Real-IP` ($remote_addr) and `X-Forwarded-For`
  ($remote_addr, no append) in `portal/nginx/labcheck-portal.site`.
- Unit: distinct forwarded IPs get distinct buckets; non-loopback peer
  spoofed header ignored (`test_m15b_proxy_ip_rate_limit_buckets`).
- Live proof through nginx: 17 login attempts with *rotating spoofed*
  `X-Real-IP`/`X-Forwarded-For` values → 15×401 then **429, 429** —
  spoofing cannot mint fresh buckets; the real peer bucket trips.

## 2. Nginx timeouts / caps / headers ✅ (CSP interim noted)
- `client_max_body_size 256k`, proxy timeouts 120 s (≥ execd 30 s queue +
  60 s wall), `nosniff`, `DENY`, `Referrer-Policy: same-origin` live-verified
  via curl response headers; CSP present (`default-src 'self'` …) with
  **interim `'unsafe-inline'`** for script/style because templates still
  carry inline blocks — nonce/external-file refactor tracked for M15-B
  hardening before pilot (documented deviation, private staging only).
- CSRF through live stack covered by staging verify (403s pre-toggle).

## 3. Same-user concurrency + live mixed soak ✅
- Same-user: 5 concurrent submits → `[503,503,503,503,200]`, attempt_no
  contiguous, no slot starvation (staging verify).
- Soak (`portal/e2e/soak_live.py`, seeded users cleaned up after):
  20 readers/editors loop (GET list + draft PUT chains), 4 submitters
  (EXP01 reference, paced 6 s), 1 hostile fork-bomb submitter — all
  through nginx → portal → execd → runsc for 90 s:
  reads n=15311 p50 37 ms p95 53 ms; drafts n=15311 p50 44 ms
  p95 220 ms (single-writer tail, 0 errors, 0 lost version chains);
  submits n=57 p50 412 ms p95 491 ms, 0 errors; hostile n=14 all
  contained. FD counts flat (portal 7→7, execd 4→4); RSS portal
  59→170 MB (allocator warm-up, stable), execd 17.3→17.4 MB; swap
  untouched; **0 leftover containers**; soak rows deleted, prod counts
  back to baseline (users 3 / attempts 5).

## 4. Playwright + kill-switch through nginx ✅
- Full journey (`portal/e2e/journey.mjs`, system Chrome, live nginx
  endpoint, execution toggled ON for the test window): register →
  dashboard → workspace → paste → autosave → Run → Submit **ACCEPTED**
  → history → reload-restore → logout → protected redirect. **ALL PASS,
  0 console errors.**
- Admin UI smoke (`admin_smoke.mjs`): admin login, users table lists
  staging student, kill-switch toggled **OFF via the real UI button**,
  final health `execution_enabled=false` re-verified by curl.

## 5. Backup timer + restore + disk guards ✅
- `labcheck-backup.timer` (every 6 h, persistent) + `.service`
  (online SQLite backup, integrity-check, 14-day pruning) installed and
  enabled; manual trigger produced
  `/var/lib/labcheck-portal/backups/labcheck-20261213091301.db`
  (`0640 labcheck-web`), `integrity_check=ok`, counts users 2 /
  attempts 4 / drafts 1 matching the live DB at trigger time;
  independent restore read-back verified integrity + identical counts.
- `SystemMaxUse=500M` journald drop-in installed; current journal
  usage 85.7 MB. Docker disk: images 1.128 GB, build cache 1.135 GB
  (bounded; root LV had 18 GB free at last check).

## 6. Full VM reboot persistence ✅ (real reboot during session)
The VM rebooted mid-session (uptime ~5.5 h at check time, no manual
service intervention beforehand). Post-boot verification
(`portal/e2e/reboot_check.py`): apport inactive, `kernel.core_pattern`
= `core`, docker/execd/portal/nginx all `active` unaided, execd socket
`0660 root:labcheck-web`, health `exec_mode=execd` +
`execution_enabled=false`, live submit ACCEPTED while toggled for the
check and **OFF again after**. 

## Remaining before M15-B sign-off execution
- This packet → final sign-off re-review (both chats).
- M15-B itself: Cloudflare **Access application first**, tunnel to
  nginx loopback only (never uvicorn :8000), `COOKIE_SECURE=true`,
  unauthenticated-401 proof from the public hostname, CSP nonce
  refactor, invite-only pilot (5–10) 24–48 h monitored.
- Carried partials (unchanged): F7 remainder, admin export,
  password-recovery flow, challenge switcher, /api/jobs recovery
  endpoint (sync-submit + attempts recovery documented).
