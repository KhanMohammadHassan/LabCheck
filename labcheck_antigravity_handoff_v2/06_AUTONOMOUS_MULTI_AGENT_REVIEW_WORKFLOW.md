# 6. Autonomous Multi-Agent Review Workflow

## 6.1 Existing review conversations

Antigravity must try to use these existing conversations via its normal authenticated browser automation/UI. Do not create duplicate chats unless the existing conversation is unavailable and the owner has authorized a replacement.

### ChatGPT — product/architecture/implementation reviewer
- Chat title: `Lab Check Monitization Future Modules`
- URL: https://chatgpt.com/c/6b1d4034-8774-83ee-b2ba-45cd00c686fb
- Review focus: product requirements, architecture, C core integration, correctness, student usability, edge cases, debugging, release acceptance.

### Gemini — independent Technical LLM reviewer
- Chat title: `LabCheck Technicle LLM`
- URL: https://gemini.google.com/app/f9e28e46167cf120
- Review focus: C/process architecture, hostile-code threat model, gVisor/runtime, privilege separation, data separation, DB concurrency, test adequacy, and performance.

## 6.2 Mandatory review loop

At each review gate, Antigravity must:

1. Create a compact review packet under `docs/reviews/`, e.g. `M11_slice1_review_request.md`. Include goal, changed files/diff summary, architecture/data flows, relevant threat boundaries, exact commands and test output, known limitations, and specific questions.
2. Open the ChatGPT URL above using Antigravity's normal browser/UI automation and the user's existing signed-in session. Post the review request in that existing chat. Include the review packet or its complete relevant content; do not send credentials/secrets.
3. Open the Gemini URL above the same way and request an independent technical/security review. Send the same factual packet plus reviewer-specific questions.
4. Read each response fully. Do not infer that submission equals approval. Capture the review date/time, result, blocking comments, non-blocking suggestions, and source conversation link/screenshot/export where available.
5. Save a review record under `docs/reviews/`, for example `M11_slice1_chatgpt_review.md` and `M11_slice1_gemini_review.md`.
6. Create a combined disposition table: comment, reviewer, severity, decision, implementation change or reason for rejection, validating test.
7. Implement all valid blocking/high-severity findings. If reviewers disagree on a security-critical point, prefer the safer option and request owner decision; do not resolve by silently ignoring one review.
8. After changes, send a concise follow-up with the exact updated diff/test evidence and ask for re-review of the resolved items.
9. Update `docs/PROJECT_STATUS.md`, `docs/DECISIONS.md`, `docs/reviews/`, and this handoff when the gate closes.

## 6.3 Required review gates

- **Gate A — ADR-001 / architecture:** already reviewed by Technical LLM. Send ChatGPT the accepted architecture summary and request product/engineering review. Record both reviewer outcomes.
- **Gate B — Slice 1 C worker contract and vertical slice:** C adapter design, CORE_OBJS linkage, JSON schema, first API flow, DB transaction model, and E2E tests.
- **Gate C — M13 sandbox design before implementation:** threat model, stage 1/stage 2 diagrams, runsc platform, mount layout, syscall/resource limits, broker protocol.
- **Gate D — M13 evidence before enabling execution:** full hostile-code test matrix, gVisor compatibility, GCC benchmarks, logs, cleanup evidence, and residual risks.
- **Gate E — generalization and EXP12 artifact handling:** 21 challenges, 112 tests, byte safety, symlink/FIFO safety, and grading parity.
- **Gate F — release candidate:** auth/CSRF, data isolation, backup/restore, load testing, TLS/ingress, incident/rollback process.

Routine UI and documentation changes do not require a reviewer round trip each time. Security, trust-boundary, data integrity, or architecture changes do.

## 6.4 Browser automation limitations and honest fallback

- Use only visible, ordinary browser interactions supported by Antigravity. Do not inspect/extract browser cookies, session tokens, password stores, or hidden account data. Do not bypass CAPTCHA, MFA, login challenges, or platform controls.
- If the existing conversation is inaccessible because of login/MFA/session/network/UI limitations, report the exact blocker in `docs/reviews/REVIEW_AUTOMATION_BLOCKER.md`. Do not claim a review happened. Continue non-security implementation where safe; do not pass security gates until independent review is obtained.
- Do not paste or upload passwords, SSH keys, API keys, student secrets, or private data to either reviewer.
- Keep reviewer prompts concise but evidence-rich. Never ask reviewers to operate the VM or perform actions; provide artifacts for assessment.
- Do not send review material to third parties or public issue trackers.

## 6.5 Standard review prompt

Use the following prompt in each existing review conversation, adapting reviewer focus:

> You are reviewing the LabCheck implementation as an independent reviewer. The attached context and evidence are the source of truth for this review. Review the stated goal, architecture, changed files, exact diffs, tests, and limitations. Identify correctness defects, security vulnerabilities, broken assumptions, academic grading parity risks, missing negative tests, performance concerns, accessibility/student usability issues, and release blockers. Separate blocking issues from optional improvements. Do not assume unshown tests passed or that architecture claims are proven. For each finding, state severity, evidence, impact, exact recommended fix, and a test that would verify the fix. If the evidence is insufficient, say exactly what additional inspection is needed. Do not rewrite scope or silently alter the canonical challenge data. Conclude with APPROVE, APPROVE WITH CONDITIONS, or BLOCK, and list conditions.

## 6.6 Required review records format

Each record must include:
- Gate and commit/hash reviewed.
- Date/time and conversation URL.
- Review request packet path.
- Reviewer verdict.
- Findings with severity and evidence.
- Antigravity disposition and linked code/test evidence.
- Re-review status.

## 6.7 Reporting cadence

Antigravity should provide the owner a concise update at the end of each meaningful work block: completed, changed files, test evidence, security/data impact, remaining work, and next action. Do not provide fake progress percentages. Base status on acceptance criteria.
