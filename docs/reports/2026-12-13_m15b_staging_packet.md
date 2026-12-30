# M15-B Staging Packet — Checks 1–6 Evidence (for final sign-off)

**Date:** 2026-12-13 · **Stack:** nginx (loopback) → systemd portal
(`labcheck-web`, `exec_mode=execd`, workers=1) → `labcheck-execd` → runsc.
**Execution is DISABLED** in the prod DB at rest; toggled ON only inside
bounded test windows and always restored OFF (verified by health checks
after every toggle cycle).

## 1. Proxy-IP integrity ✅
- App: `_client_ip()` trusts `X-Real-IP` only from loopback/testclient
  peers (production uvicorn binds 127.0.0.1 only, so all external traffic
  arrives via nginx, which overwrites the header).
- Nginx: `X-Real-IP $remote_addr`, `X-Forwarded-For $remote_addr`
  (overwrite, never append client chain).
- Unit/API: distinct forwarded IPs → distinct buckets; non-loopback
  spoofed header ignored; limiter keys pruned by opportunistic sweep.
- **Live proof:** 17 login attempts through nginx with *rotating spoofed*
  `X-Real-IP`/`X-Forwarded-For` → 401×15 then **429, 429** — spoofing
  cannot mint fresh buckets.

## 2. Nginx timeouts / caps / headers ✅ (CSP interim noted)
- `client_max_body_size 256k`; proxy timeouts 120 s (≥ execd 30 s queue
  + 60 s wall). Live headers verified: `nosniff`, `DENY`,
  `Referrer-Policy: same-origin` (nginx-owned; app-side duplicate
  removed in M15-B), HSTS, CSP
  `script-src 'self'` (no unsafe-inline after template refactor) with
  **interim `style-src 'unsafe-inline'`** (CodeMirror inline styles) —
  script-src strictness is the pilot-relevant directive per ChatGPT.
- Origin is **loopback-only**: nginx binds `127.0.0.1:80` + `[::1]:80`;
  direct tailnet/LAN probes to :80 and :8000 are refused (verified from
  the Mac). CSRF through live stack covered in staging verification.

## 3. Same-user concurrency + mixed soak ✅
- Same-user ×5 concurrent submits: `[503→409 ×4, 200]` after the M15-B
  remap (per-user busy now **409 Conflict**, reserving 503 for
  kill-switch/execd failures), exactly one success, contiguous
  `attempt_no`, no 5xx.
- 90 s mixed soak through nginx (20 readers/editors + 4 paced
  submitters + 1 hostile fork-bomb submitter, all via the real
  sandbox): reads p95 53 ms; drafts p95 220 ms zero errors/lost
  writes; submits n=57 p50 412 ms p95 491 ms zero 5xx; hostile n=14
  contained. FDs flat (portal 7→7, execd 4→4), execd RSS flat,
  portal RSS warm-up plateau explained by allocator arenas (no FD/key
  growth; limiter sweep added). Zero leftover containers; soak rows
  deleted and prod counts returned to baseline.

## 4. Playwright + kill-switch through nginx ✅
- Full journey (`portal/e2e/journey.mjs`, system Chrome, live nginx
  endpoint via SSH tunnel, strict CSP active): register → dashboard →
  workspace → autosave → Run → Submit **ACCEPTED** via sandbox →
  history → reload-restore → logout → protected redirect.
  **JOURNEY_ALL_PASS, 0 console errors** (no CSP violations).
- Admin UI smoke (`admin_smoke.mjs`): admin login, users table renders,
  kill-switch toggled via the real UI button both ways, final state
  verified `execution_enabled=false` by health check.

## 5. Backup timer + disk guards ✅
- `labcheck-backup.timer` (6 h, persistent) + service (online SQLite
  backup, integrity_check, 14-day prune) installed and enabled;
  manual trigger produced
  `/var/lib/labcheck-portal/backups/labcheck-20261213091301.db`
  (0640 labcheck-web), `integrity_check=ok`, counts users 2 /
  attempts 4 / drafts 1; independent restore read-back identical.
- Journald `SystemMaxUse=500M` drop-in (current usage 85.7 MB);
  docker df bounded (images 1.128 GB, build cache 1.135 GB, root LV
  ~18 GB free at last check). Off-VM backup copies are a pilot-hygiene
  recommendation (Gemini), owner action.

## 6. Full VM reboot persistence ✅ (real reboot)
The VM rebooted mid-session; at check time uptime was ~5.5 h with **no
manual service intervention beforehand**. Verified unaided autostart:
apport inactive, `kernel.core_pattern=core`, docker / labcheck-execd /
labcheck-portal / nginx all `active`, execd socket `0660
root:labcheck-web`, health `exec_mode=execd` +
`execution_enabled=false`, live submit ACCEPTED while toggled for the
check and OFF again after (`portal/e2e/reboot_check.py`).

## Remaining (M15-B execution, needs owner Cloudflare account)
1. Create Cloudflare **Access** application FIRST (self-hosted,
   owner-email-only, default-deny, MFA) for the chosen hostname.
2. Create named tunnel → route hostname to `http://127.0.0.1:80`
   (nginx loopback), enable Protect-with-Access/JWT validation.
3. Flip `COOKIE_SECURE=true` (env file) + restart portal; verify
   unauthenticated browser → Access login (302 = pass, not failure),
   non-allowlisted identity denied, owner reaches portal,
   `/api/*` unauthenticated blocked at Access, Run/Submit still 503.
4. Two-IP rate-limit proof through the live tunnel (home +
   hotspot second IP; spoofed CF-Connecting-IP ignored) — pilot gate.
5. Separate execution-enable sign-off → toggle ON → invite-only
   pilot (5–10 students, 24–48 h monitored: execd errors, queue
   depth, VM memory) → widen only after clean soak.
