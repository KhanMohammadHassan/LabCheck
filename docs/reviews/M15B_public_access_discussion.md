# M15-B Public Access ($0) — LLM Discussion Record

**Date:** 2026-12-13 · **Consulted:** ChatGPT (`Lab Check Monitization Future Modules`,
Owner/product LLM) + Gemini (`LabCheck Technicle LLM`, technical LLM) via owner's
logged-in Chrome. Owner chose: *Funnel paused → verify → owner 2-IP hotspot test →
pilot execution ON on Funnel (temporary bridge), Cloudflare domain route in parallel.*

## Owner facts established

- GitHub Education **already Verified (Student, 2026-12-06 → 2028-12-06)** with
  institutional email verified on the GitHub account (owner screenshots) — the
  GitHub Student Developer Pack free-domain offers (.me Namecheap / .tech /
  Name.com select) are claimable **today**, no approval wait.
- whois 2026-12-13: `labcheck.me` not found (likely available), `labcheck.tech`
  available; `labcheck.dev/.app/.live/.software/.studio` taken.
- Server already Tailscale-enrolled: `labcheck-server.tail49f31e.ts.net`,
  MagicDNS on, client 1.106.5. `cloudflared`/`ngrok` not installed.

## ChatGPT verdict (Owner LLM)

- Ranking: **B (Student-Pack domain → Cloudflare Access + named tunnel, $0 yr-1)
  > A (Tailscale Funnel now) > C (ngrok free) > D (Quick Tunnel demo-only)**.
- `GO: Tailscale temporary bridge` + `GO: Cloudflare long-term route`, in parallel.
- **Execution must be OFF before any public ingress** (mandatory); verify Run/Submit
  503; no student invites during owner-only staging.
- Funnel temporary pilot (5–10 invitees) acceptable **conditionally** after separate
  approval: invite-only, Argon2, per-account/IP limits verified from two real IPs,
  kill-switch tested, 7/14-day review (beta bandwidth unpublished).
- Correction to pre-brief: Funnel HTTP proxy forwards client IP (`X-Forwarded-For`)
  from the observed source — must test live; don't rely on `CF-Connecting-IP` here.
- Owner checklist for B: verify institutional email in GitHub Education, claim
  domain at ₹0 (read renewal terms, disable unwanted auto-renew, 30-day expiry
  reminder — fallback is the Funnel URL, never an unexpected renewal charge),
  free Cloudflare account (MFA; Zero Trust Free may ask card details — stay ₹0),
  nameservers, Access app, `cloudflared login` approval.
- ngrok free: 1 GB/mo, 20k req/mo, stable dev domain, browser interstitial.
  Quick Tunnel: random URL per restart, 200 concurrent, `--allowed-mail` exists.

## Gemini verdict (Technical LLM)

- **GO Funnel + execution OFF after nginx fixes; CONDITIONAL GO pilot ON Funnel**
  (24–48 h bridge) once the live checklist passes.
- Command (persistent): `sudo tailscale funnel --bg --https=443 http://127.0.0.1:80`;
  emergency shutoff: `sudo tailscale funnel --https=443 off`.
- **CRITICAL must-fix:** switch `real_ip_header CF-Connecting-IP` →
  `X-Forwarded-For` (+`real_ip_recursive on`, loopback trust) for the funnel phase.
  Funnel does not strip client-supplied `CF-Connecting-IP`, so the old setting
  lets any visitor mint rate-limit buckets (or collapses all to loopback).
  Flip back to `CF-Connecting-IP` for the Cloudflare phase.
- **Block `/admin` + `/api/admin` on funnel traffic** (`Tailscale-Funnel-Request`
  present → 403); admin remains SSH-loopback/tailnet-only while public.
- `COOKIE_SECURE=true` mandatory on public HTTPS; verified Chrome still sends
  Secure cookies over `http://127.0.0.1` SSH-tunnel testing.
- CSRF is token-based (no Origin/scheme check) — https→http funnel hop safe.
- Live checklist gating pilot-ON: headers/cookie flags + Playwright over funnel
  URL; 17 rotating-spoof logins → 401×15 then 429,429; 2-IP separation (IP#2
  still 401/200 while IP#1 is 429); unauth `/api/challenges` 401, paused
  Run/Submit 503 with draft PUT 200; funnel-admin 403 public vs 200 private;
  reboot persistence (`funnel status` still publishing, execution still OFF).

## Applied pre-exposure prep (2026-12-13, before funnel enable)

1. Execution toggled **OFF** (kill-switch, `STATE=disabled`, health verified).
2. Repo `portal/nginx/labcheck-portal.site` updated for funnel phase
   (XFF real-IP, funnel-admin 403 block, phase-flip comments) and installed
   (backup `labcheck-portal.bak-prefunnel-20261213`); `nginx -t` ok, reloaded.
3. `LABCHECK_COOKIE_SECURE=true` in `/etc/labcheck/portal.env`; portal restarted;
   login `Set-Cookie` verified `HttpOnly; SameSite=lax; Secure`; Chromium login
   over SSH tunnel (http 127.0.0.1) still reaches dashboard, 0 console errors.

## Pending owner actions (in order)

1. Enable Funnel on the tailnet (one click): the `tailscale funnel` command
   prints a `login.tailscale.com/f/funnel?node=…` URL for the node owner.
2. Claim `labcheck.me` (or `.tech`) at ₹0 via the Student Pack Namecheap/.tech
   offer; note renewal date, disable auto-renew.
3. Create free Cloudflare account (+MFA) when the domain is claimed.
4. Phone-hotspot 2-IP test once the funnel URL is live (gates execution ON).

## Funnel live verification (2026-12-13, after owner tailnet enable click)

`tailscale funnel --bg --https=443 http://127.0.0.1:80` → public
`https://labcheck-server.tail49f31e.ts.net` (persistent bg state).
Execution still **OFF**. Results from owner Mac + server nginx header capture
(temp `labcheck-headers.log`, removal pending after hotspot test):

- Health via funnel `200 exec_mode=execd execution_enabled=false`; strict CSP,
  HSTS, `server: nginx`; after app-side dedupe redeploy, `nosniff`/`DENY`
  appear exactly once (portal tests 10/10).
- Unauth `GET /api/challenges` → 401. Login → 200 + `Secure` cookie; CSRF token
  works over funnel (token-based, scheme-agnostic): draft `PUT` → 200
  (version 1→2), Run/Submit → 503 paused, no-CSRF POST → 403.
- Playwright (Chromium) over funnel URL: login → dashboard → workspace loads,
  0 console errors.
- Header capture proves both paths: tailnet clients arrive
  `funnelreq="-"`, source = tailnet IP (spoofed `XFF` overwritten by proxy,
  spoofed `CF-Connecting-IP` passed but ignored by nginx); internet clients
  arrive `funnelreq="?1"` with true public IP (scanner probes seen within
  minutes — URL is not secret, admin block + app auth are the gates).
  Hence public `/admin` 403 fires for internet traffic; tailnet/SSH admin
  unaffected by design.
- Spoof burst (17 logins, rotating fake `XFF`/`CF-Connecting-IP`/`X-Real-IP`):
  `401×8, 429×9` — fake headers never mint buckets; real bucket trips at limit.

Pending gates before execution ON: owner public-path test with Tailscale OFF
(home Wi-Fi trips home bucket → hotspot shows fresh 401 + `/admin` 403 + valid
login 200), and funnel reboot-persistence check at next VM reboot
(`tailscale funnel status` still publishing; `--bg` config is persistent-state).

## Completion (2026-12-13, same day): pilot execution ON via Funnel

All gates closed, in order:

1. **Public-path test (agent-run):** Mac Tailscale temporarily disconnected →
   true internet path from home IP `103.133.11.137`: health 200, `/admin` and
   `/api/admin/overview` → **403**, unauth challenges 401, valid login 200 +
   `Secure` cookie, Run → 503 paused; spoof burst (rotating fake
   `XFF`/`CF-Connecting-IP`/`X-Real-IP`) → `401×9, 429×8` + staying 429 —
   bucket keying stayed on the real source IP (header log shows rotating
   spoofed `CF` values ignored). Tailscale reconnected cleanly.
2. **2-IP separation:** owner opened/logged into the dashboard on phone
   **without Tailscale** (cellular public IP) while the home public bucket was
   tripped at 429 — distinct bucket keys by resolved source IP (header-log
   mechanics + owner confirmation).
3. **Reboot persistence (real VM reboot):** fresh boot unaided — docker,
   execd, portal, nginx, tailscaled all active; **Funnel still publishing**
   443→127.0.0.1:80; `core_pattern=core`, apport inactive; execution still
   OFF (DB-persistent kill-switch).
4. **Execution ON + live proof:** kill-switch enabled (note:
   `toggle_exec.py` fixed for Secure-cookie echo over loopback http);
   funnel health `execution_enabled=true`; live Run via funnel returned
   `7 is a prime number.` and Submit graded **ACCEPTED 8/8 (10.00/10)** in
   the gVisor sandbox. Temp nginx header-capture log removed after use.

**Pilot state:** public at `https://labcheck-server.tail49f31e.ts.net`
($0, Funnel bridge), invite-only registration, execution ON. Admin/kill-switch
UI reachable only via SSH tunnel (public `/admin*` = 403 by design).
**Still pending (non-blocking):** owner claims `labcheck.me` (Student Pack,
already verified) → Cloudflare Access + named tunnel/durable domain route
per M15-B Step 1/2 sign-offs; off-VM backup copies (owner hygiene).

## Open registration (2026-12-30, owner decision)

Invite-only registration removed at owner's request: **anyone can now create
an account at `/register` without an invitation code** (plain `student` role,
no cohort). Implementation: `invite_code` is optional in `RegisterRequest`;
absent/blank → open registration; a code supplied by older API clients is
still validated/consumed (cohort/role assignment) for backward compatibility.
UI invite field removed (register page/nav/login copy updated). Existing
invites/admin invite endpoints remain but are no longer required. Mitigations
unchanged: register rate limit (10/min/IP), duplicate username/email 409,
password ≥10 + Argon2id, per-user execution serialization, admin kill-switch.
Verified live: portal tests 10/10 (incl. new open-registration assertion),
redeployed (execution still ON), API register without code → student + Run OK,
browser form register → dashboard with 0 console errors, existing logins OK.
