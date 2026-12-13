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
| **M13** | `gVisor/runsc` Hyper-V verification, `labcheck-execd` broker, hostile-code tests | **Gate D2 hardening implemented & verified; re-review pending** | Compiler uid 10002 isolation (B1 leak closed, verified), thread-counting supervision + unconditional UID reap (B2), shm/env lockdown (B5), broker schema/meta-authority/caps (B4/B6), ASAN fuzz 12/12, strace no-exec proof. Hostile expanded **42/42**, sandbox parity 21/21 (112/112). Execution remains disabled until D2 re-review lifts Gemini BLOCK. Evidence: `docs/reports/2026-12-13_gate_d2_hardening.md`. |
| **M14** | Generalize all 21 challenges, `EXP12-Q01` artifacts, admin console, load tests | **Pending (Gate E)** | — |
| **M15** | HTTPS, Cloudflare Tunnel/ingress, backups, invite cohort, release | **Pending (Gate F)** | Requires owner sign-off. |

## Known Open Items / Blockers
- `LabCheck_Official_Challenge_Inventory_v0.1.md` is absent from repo/VM; `data/challenges/` remains untouched.
- ~~`labcheck-sessionctl` sudoers wildcard~~ **Retired 2026-12-13**: sudoers rule, sessionctl script, session unit template, and launcher moved to `/root/labcheck-retired-20261213/` (manifest + hashes; rollback documented in the Gate D evidence report). `labcheck-web` now has no sudo rights.
- `labadmin` has `SUDO_NOPASSWD=no` and is not in `docker` group; M13 privileged installs used owner-provided interactive sudo for this session only (nothing stored on the server). Portal deployment to `/opt` (M15) still needs a sanctioned deploy path.
- Gate B/C/D reviews **obtained 2026-12-13** (ChatGPT CONDITIONS / Gemini BLOCK); next is Gate D2 hardening sprint + re-review in both chats before M14 completion/public execution. See `docs/reviews/M13_gate_d_disposition.md`.
