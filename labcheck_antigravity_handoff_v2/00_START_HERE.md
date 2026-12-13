# LabCheck — Antigravity Primary Implementation Handoff

**Handoff version:** 2.0  
**Prepared:** 2026-12-12  
**Repository:** https://github.com/KhanMohammadHassan/LabCheck  
**Ubuntu VM:** `labcheck-server`  
**Repository path:** `/home/labadmin/LabCheck`  
**Current portal runtime path:** `/opt/labcheck-portal`

## Read these files first

1. `01_PRODUCT_AND_ARCHITECTURE_DECISION.md`
2. `02_VERIFIED_BASELINE_AND_CURRENT_STATE.md`
3. `03_FULL_IMPLEMENTATION_ROADMAP.md`
4. `04_SECURITY_THREAT_MODEL_AND_ENGINEERING_RULES.md`
5. `05_TECHNICAL_LLM_REVIEW_AND_GUARDRAILS.md`
6. `06_AUTONOMOUS_MULTI_AGENT_REVIEW_WORKFLOW.md`
7. `07_ANTIGRAVITY_MASTER_PROMPT.md`
8. `08_OWNER_DECISIONS_AND_OPEN_ITEMS.md`
9. Read the original source documents in `source/` without silently changing their content.

## Mission

Deliver the **complete, polished, secure, beginner-friendly LabCheck web platform**. Do not optimize for the fastest public beta. The target student may have no Linux, terminal, Vim, or local compiler experience. The product should work as a familiar browser learning workspace: sign in, choose a practical, read the exact question and I/O contract, edit C code, run it, submit it, understand feedback, and resume later with progress preserved.

## Architecture decision for implementation

**Proceed with ADR-001 Option B:** Browser-Native Workspace + reused C11 evaluation core + two-stage ephemeral execution/grading boundary. The Technical LLM approved Option B with targeted guardrails. This is the active engineering direction; do not continue building the old `ttyd` + ncurses + Vim terminal as the primary student workflow. The original Product Spec file in `source/` is preserved unchanged and still carries its earlier “pending ADR” header; this v2 handoff records the subsequent review outcome and current implementation direction.

Keep the original `./build/labcheck` CLI working as a local reference/fallback. The old ttyd/Docker terminal work is a proof of concept and a source of operational lessons, not the target student product.

## Antigravity's role and authority

Antigravity is the **primary implementation agent** and should own ordinary engineering work end to end: inspect, plan, code, test, debug, document, maintain the project status, and prepare releases. The owner explicitly does not want to relay review reports manually. Antigravity must use the existing authenticated browser sessions and the review workflow in `06_AUTONOMOUS_MULTI_AGENT_REVIEW_WORKFLOW.md` to request reviews from both ChatGPT and Gemini at defined gates.

ChatGPT is the product/architecture co-reviewer and implementation/debugging partner. Gemini's existing Technical LLM conversation is the independent technical/security reviewer. The human user remains the final owner for irreversible/public release decisions.

## Immediate instructions

1. Reconcile live VM/repository state. This handoff is a snapshot, not proof of current state.
2. Preserve uncommitted changes and user data. Never reset/clean blindly.
3. Read `PRODUCT_SPEC_v0.1.md` and `ADR-001-product-architecture_proposed.md` in `source/`.
4. Treat the Technical LLM report in file 05 as a review outcome, not as a substitute for inspecting source code and proving the claims.
5. Stop work on the proposed dynamic `ttyd` session controller. Inspect whether it was installed. Do not install the old `labcheck-sessionctl`/sudoers-wildcard design. Option B uses a narrow `labcheck-execd` Unix-socket broker for bounded execution jobs.
6. Start with a source-level audit of existing C APIs and `Makefile` object groups. Then implement a thin headless worker and the first end-to-end web vertical slice.
7. Keep session/code execution disabled until M13 isolation gates pass. Reading/editing can be developed and tested with a mock executor.
8. Do not expose the service publicly until release gates and owner sign-off are met.

## Credential policy

No VM password, private key, passphrase, API token, browser cookie, or session secret is included in this pack. Use Antigravity's configured SSH key/agent or secure credential mechanism. Never ask a reviewer to receive credentials. The VM password previously disclosed in chat should be rotated if that has not already been done.
