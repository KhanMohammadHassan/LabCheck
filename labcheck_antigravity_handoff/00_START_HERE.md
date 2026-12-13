# LabCheck: Antigravity Handoff Pack

**Purpose:** Transfer implementation ownership to Antigravity so it can take LabCheck from a validated C practical CLI and a working portal skeleton to a complete, polished, easy-to-use student learning platform.

**Project repository:** https://github.com/KhanMohammadHassan/LabCheck  
**Server:** Ubuntu VM `labcheck-server`  
**Project directory on VM:** `/home/labadmin/LabCheck`  
**Portal directory on VM:** `/opt/labcheck-portal`

Read these documents in order:

1. `01_PRODUCT_AND_PROJECT_CONTEXT.md`
2. `02_VERIFIED_CURRENT_STATE.md`
3. `03_FULL_DELIVERABLE_ROADMAP.md`
4. `04_SECURITY_AND_AGENT_OPERATING_RULES.md`
5. `05_DECISIONS_AND_OPEN_QUESTIONS.md`

## Mission

Deliver the complete LabCheck product, not merely a quick beta. The product must be understandable to first-year engineering students who may have little or no Linux, terminal, Vim, or C toolchain experience. The expected student experience should be simple: open the site, sign in, choose the prescribed practical, read the task, write code, run it, understand failures, submit, and see saved progress.

Antigravity is the primary implementation agent. ChatGPT and a separate Technical LLM act as architecture guides, reviewers, debugging support, and quality auditors. The human project owner is the final product owner.

## Operating mandate

- Begin with a fresh inspection of the repository and VM. This handoff records the last known state, not a guarantee that no state has changed since it was written.
- Own the implementation end to end: inspect, plan, implement, test, document, and report. Do not stop after producing a plan or a landing page.
- Do not ask the owner to repeat information already present in this pack. Ask only when a genuine product decision cannot be resolved safely from the repository and requirements.
- Keep the existing CLI usable as a reference/fallback while evolving the product.
- Preserve academic correctness, challenge scope, evaluation behavior, student data, and security boundaries.
- Make small, reviewable commits or checkpoints. Keep a changelog and update the handoff/status documents as the system evolves.
- Do not claim a feature is complete until it has been run and verified in the actual environment.

## Credential handling

The owner supplied a VM password in chat and asked for it to be placed in the handoff. **Do not copy, store, print, commit, or repeat that password.** It is intentionally excluded from this pack. Because it was disclosed in chat, the owner should rotate it. Configure Antigravity access using its secure credential flow or SSH key/agent support. Never put passwords, private keys, API tokens, session secrets, or production credentials in Markdown, source code, shell history, screenshots, Git, or logs.

The owner has authorized autonomous routine implementation and testing. That does not authorize unsafe credential handling, disabling security protections, exposing an unreviewed service to the Internet, or deleting important data without a recoverable backup. See `04_SECURITY_AND_AGENT_OPERATING_RULES.md`.
