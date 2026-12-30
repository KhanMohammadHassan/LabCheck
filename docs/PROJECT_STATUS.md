# LabCheck Project Status

**Last Updated:** 2026-12-13  
**Active Branch:** `feat/web-platform`  
**Active Architecture:** ADR-001 Option B (Browser-Native Workspace + C Core + Two-Stage Sandbox)

## Milestone Status

| Milestone | Scope | Status | Gate / Notes |
|---|---|---|---|
| **M0–M10** | C11 CLI (`./build/labcheck`), `21/21` bundles (`112` tests), `53/53` unit tests, portal skeleton | **Verified Baseline** | CLI regression baseline passes (`53/53`, `21/21`, `112/112`). |
| **Gate A** | ADR-001 Option B Architecture Decision | **Closed (Approved w/ Guardrails)** | Technical LLM approved Option B; ChatGPT Gate A review queued alongside Gate B or via browser workflow. |
| **M11** | `portal/` foundation, `build/labcheck_eval_worker`, Slice 1 (`EXP01-Q01`, `EXP04-Q02`) | **Implemented (Gate B Packet Ready)** | `build/labcheck_eval_worker` passes `21/21` (`112/112`) parity + negative tests; Slice 1 `pytest` passes (`3/3`); Gate B review packet at `docs/reviews/M11_slice1_review_request.md` (browser automation blocked in headless VM session). |
| **M12** | Full auth, invites, CSRF, SQLite persistence, CodeMirror 6 workspace | **In Progress (with Slice 1)** | Built into Slice 1 foundation. |
| **M13** | `gVisor/runsc` Hyper-V verification, `labcheck-execd` broker, hostile-code tests | **Gate D2 accepted — BLOCK lifted for M14 (execution still disabled)** | D2 re-review 2026-12-13: Gemini APPROVE WITH CONDITIONS (B1/B2/B4/B5/B6 closed; B3 = Gate B2 proof first in M14), ChatGPT APPROVE WITH CONDITIONS (F3/F4 closed; F1 descendant-tree + F2 execveat checks, new F9 NPROC-isolation proof assigned to M14). Hostile 42/42, parity 21/21. Records: `docs/reviews/M13_gate_d2_*_rereview.md`. |
| **M14** | Generalize all 21 challenges, `EXP12-Q01` artifacts, admin console, load tests | **Conditionally closed (re-review 2026-12-13)** | Both reviewers APPROVE WITH CONDITIONS: Gemini BLOCK lifted for M15-A; ChatGPT M15-A approved with safeguards, M15-B not yet. Carried into M15-A staging: F7 completion, admin/filter/Load-Code browser tests, deployed-stack load, sync-submit recovery proof. Records: `docs/reviews/M13_gate_d2_*_rereview.md`. |
| **M15** | HTTPS, Cloudflare Tunnel/ingress, backups, invite cohort, release | **PILOT LIVE via $0 Funnel bridge (2026-12-13)** | Public `https://labcheck-server.tail49f31e.ts.net` (Tailscale Funnel → loopback nginx), execution **ON** for invite pilot after all gates: public-path admin 403 + spoof-immune buckets, phone 2-IP separation, real reboot persistence (funnel auto-restores), live Run + Submit ACCEPTED 8/8 over funnel. Invite-only; admin/kill-switch via SSH tunnel only (public `/admin*` 403). Next: owner claims free `labcheck.me` (Student Pack verified) → Cloudflare Access + named-tunnel durable route; 24–48 h pilot monitoring. **Registration opened 2026-12-30** (no invite code required; supplied codes still validated for compat) — verified live via API + browser form. Records: `docs/reviews/M15B_public_access_discussion.md`, `M15B_signoff_*.md`. |

## Known Open Items / Blockers
- `LabCheck_Official_Challenge_Inventory_v0.1.md` is absent from repo/VM; `data/challenges/` remains untouched.
- ~~`labcheck-sessionctl` sudoers wildcard~~ **Retired 2026-12-13**: sudoers rule, sessionctl script, session unit template, and launcher moved to `/root/labcheck-retired-20261213/` (manifest + hashes; rollback documented in the Gate D evidence report). `labcheck-web` now has no sudo rights.
- `labadmin` has `SUDO_NOPASSWD=no` and is not in `docker` group; M13 privileged installs used owner-provided interactive sudo for this session only (nothing stored on the server). Portal deployment to `/opt` (M15) still needs a sanctioned deploy path.
- Gate B/C/D reviews obtained 2026-12-13; **Gate D2 re-review lifted the BLOCK for M14** (both reviewers APPROVE WITH CONDITIONS). Open carried items: B3/Gate B2 concurrency proof (first M14 task), F1 descendant-tree + F2 execveat/malicious-artifact checks, F5/F7 M14 mandatory suites, F9 NPROC isolation proof. Execution stays disabled until M15 gates. See `docs/reviews/M13_gate_d_disposition.md`.
