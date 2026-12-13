# M15-B Step-1 Sign-off — Gemini Technical LLM

- **Scope:** staging packet checks 1–6 (evidence summary in chat)
- **Date:** 2026-12-13 · **Reviewer:** Gemini (`LabCheck Technicle LLM`)
- **Conversation:** https://gemini.google.com/app/f9e28e46167cf120
- **Verdict:** **APPROVE WITH CONDITIONS for M15-B Step 1** (Access + Tunnel
  to loopback + `COOKIE_SECURE=true`, execution OFF). **HOLD** on pilot
  execution until the 5 pre-pilot proofs below pass.
- **Capture method:** owner's logged-in Chrome (browse), full response extracted 2026-12-13.
- **Prior record:** `M13_gate_d2_gemini_rereview.md` (D2 re-review, BLOCK lifted for M14).

---

Gemini said

VERDICT: APPROVE WITH CONDITIONS for M15-B Step 1 (Cloudflare Access + Tunnel to http://127.0.0.1:80 + COOKIE_SECURE=true, execution remaining OFF).

No objections and no missing pre-tunnel preconditions remain. All staging defects from the last review are cleanly closed ahead of the tunnel: strict CSP (script-src 'self', zero 'unsafe-inline', Playwright verified), single Nginx-owned Referrer-Policy + HSTS, same-user busy lock remapped to 409 ([409,409,409,409,200], zero 5xx), rate-limiter expiry sweep, and verified loopback-only origin binding (127.0.0.1:80 / [::1]:80 with external tailnet probes to :80 and :8000 refused).

## Step 1 Execution Notes (verify during tunnel ingress testing; none block creating the tunnel)

- **Tunnel https → Loopback http Scheme Alignment:** cloudflared talks to Nginx over plain HTTP (127.0.0.1:80) while the browser uses https://<host>. Confirm Nginx passes `proxy_set_header X-Forwarded-Proto https;` (or $http_x_forwarded_proto) and FastAPI/Uvicorn (`--proxy-headers --forwarded-allow-ips=127.0.0.1`) recognizes the external https scheme so login redirects and same-origin CSRF Origin checks do not break or reject valid https://<host> POST/PUT requests.
- **Access + cloudflared JWT Validation:** enabling Protect with Access / JWT validation in the tunnel ingress config ensures cloudflared itself drops any request lacking a valid Cf-Access-Jwt-Assertion before it ever touches Nginx.
- **Running the Two-IP Proof Safely Behind Owner-Only Access:** because Access will cover the entire hostname during Step 1, authenticate through Cloudflare Access (owner email) on both home broadband and mobile hotspot first, then fire bad LabCheck logins against /api/auth/login from IP #1 until 429 while confirming IP #2 still gets 401/200 (and spoofing X-Real-IP / X-Forwarded-For / CF-Connecting-IP from IP #1 still hits 429). That proves live end-to-end CF-Connecting-IP resolution without lowering the Access perimeter.

## Exact Proofs Required for M15-B Step 2 Sign-Off (Enabling Pilot Execution)

Bring back a short post-tunnel log covering these 5 items to get final sign-off before scoping Access down to /admin* + /api/admin* and flipping execution_enabled = true for the 5–10 student pilot:

1. **Access Perimeter Proof (Execution OFF):** Unauthenticated curl to https://<host>/api/challenges returns Cloudflare Access 302/block; non-allowlisted email is denied at Access; owner reaches the portal over HTTPS.
2. **HTTPS Auth, Cookie, Header, & Paused Behavior:** Live curl -I / DevTools confirms single deduplicated headers (HSTS, strict CSP, nosniff, DENY, Referrer-Policy), session cookie carries Secure; HttpOnly; SameSite=Lax, same-origin PUT /draft returns 200, cross-origin POST returns 403, and POST /run + POST /submit return 503 while paused; live Playwright run over https://<host> shows 0 console/CSP errors.
3. **Live Two-IP Rate-Limit Separation:** Home broadband vs. mobile hotspot proof through the live https:// tunnel showing independent 429 buckets and spoofed-header immunity.
4. **cloudflared Service Hardening & Restart Persistence:** cloudflared.service enabled (After=network-online.target nginx.service, Restart=on-failure) and verified cleanly recovering tunnel connectivity after a service restart (or VM reboot).
5. **Pilot Rollout Perimeter Plan:** Confirm that when / opens to the 5–10 invited students, Cloudflare Access remains permanently enforced on /admin* and /api/admin* (owner email only), and confirm one manual test of your admin CLI password-reset command + off-VM backup copy plan.

Proceed with M15-B Step 1 now.
