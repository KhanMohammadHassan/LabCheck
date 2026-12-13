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
| **M13** | `gVisor/runsc` Hyper-V verification, `labcheck-execd` broker, hostile-code tests | **Implemented; reviews BLOCK/CONDITIONS — Gate D2 hardening next** | runsc systrap verified; hostile 23/23; sandbox parity 21/21. Retrospective Gate B/C/D reviews obtained 2026-12-13 via owner's Chrome: ChatGPT APPROVE WITH CONDITIONS, Gemini **BLOCK (B1–B6)** — compiler-as-root hidden-input leak reproduced live, setsid/thread supervision escapes. Portal execution remains disabled until D2 fixes + re-review pass. Records: `docs/reviews/M13_gate_d_*_review.md`, disposition `docs/reviews/M13_gate_d_disposition.md`. |
| **M14** | Generalize all 21 challenges, `EXP12-Q01` artifacts, admin console, load tests | **Pending (Gate E)** | — |
| **M15** | HTTPS, Cloudflare Tunnel/ingress, backups, invite cohort, release | **Pending (Gate F)** | Requires owner sign-off. |

## Known Open Items / Blockers
- `LabCheck_Official_Challenge_Inventory_v0.1.md` is absent from repo/VM; `data/challenges/` remains untouched.
- ~~`labcheck-sessionctl` sudoers wildcard~~ **Retired 2026-12-13**: sudoers rule, sessionctl script, session unit template, and launcher moved to `/root/labcheck-retired-20261213/` (manifest + hashes; rollback documented in the Gate D evidence report). `labcheck-web` now has no sudo rights.
- `labadmin` has `SUDO_NOPASSWD=no` and is not in `docker` group; M13 privileged installs used owner-provided interactive sudo for this session only (nothing stored on the server). Portal deployment to `/opt` (M15) still needs a sanctioned deploy path.
- Gate B/C/D reviews **obtained 2026-12-13** (ChatGPT CONDITIONS / Gemini BLOCK); next is Gate D2 hardening sprint + re-review in both chats before M14 completion/public execution. See `docs/reviews/M13_gate_d_disposition.md`.
