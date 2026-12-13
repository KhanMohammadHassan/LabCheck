# Release-Candidate Re-review — ChatGPT (product/architecture co-reviewer)

- **Scope:** commits `b8d86a4..734f5b6` (evidence summary supplied in chat + in-thread PRODUCT_SPEC/ADR uploads; reviewer had not inspected the local-only diff)
- **Date:** 2026-12-13 · **Reviewer:** ChatGPT (`Lab Check Monitization Future Modules`)
- **Conversation:** https://chatgpt.com/c/6b1d4034-8774-83ee-b2ba-45cd00c686fb
- **Verdict:** **APPROVE WITH CONDITIONS** — M14 conditional closure (not formally complete), **M15-A approved with safeguards**, M15-B not approved yet
- **Capture method:** owner's logged-in Chrome (browse), full response extracted 2026-12-13 (tables flattened from innerText).

---

## 1. Updated gate decisions

| Gate | Verdict | Reason |
|---|---|---|
| Gate B2 | Approved | Core concurrency, persistence and submission behavior have strong evidence |
| Gate C | Approved | gVisor systrap architecture and execution boundary accepted |
| Gate D2 | Accepted with residual conditions | Compiler isolation, privilege checks, resource controls and hostile tests substantially addressed |
| M14-A | Accepted | All challenges and differential fixtures reported passing |
| M14-B | Accepted | EXP12 artifact handling and race testing substantially complete |
| M14-C | Conditional | Several browser workflows remain untested |
| M14-D | Conditional | Full-stack deployed load test remains outstanding |
| M14 overall | Not formally complete | Outstanding acceptance evidence and Product Spec deviations |
| M15-A | Approved with safeguards | Private deployment can proceed |
| M15-B | Not approved yet | External exposure and student execution release conditions remain |

## 2. Is M14 complete?

Not quite, under the existing acceptance criteria. The engineering work is substantially complete. I would not send Antigravity back to redesign M14 or repeat already successful tests. The important remaining items:

| Outstanding item | Priority | Required action |
|---|---|---|
| F7 full transport boundary matrix | High | Complete missing framing and size-boundary tests |
| Admin page browser journey | High | Exercise actual admin workflows in Chrome |
| Load-Code functionality | Medium | Browser verification |
| Dashboard filters | Medium | Browser verification |
| Full deployed-stack load test | High | Perform under M15-A staging deployment |
| Compile-error per-test representation | Medium | Document or normalize the API contract |
| Challenge switcher | Product gap | Implement or formally accept dashboard-mediated navigation |
| Password recovery | Product decision | Agree an account recovery procedure |
| Admin export | Product gap | Implement under M15 or formally defer |
| Interrupted-submit recovery | High | Prove attempts-list recovery cannot create duplicate attempts |

Three specific concerns:
A. **Synchronous submission recovery** — Product Spec describes retrieving job status after a disconnected Run/Submit. Current synchronous submission + attempts history is potentially acceptable, but needs a proper browser test: submit, disconnect Chrome mid-execution, reconnect, check result available, confirm retry does not duplicate the attempt. If reliable, document synchronous design as accepted alternative to /api/jobs/{id}.
B. **SQLite contention** — 665 ms p95 tail at 50 editors is not a release blocker. Do not introduce PostgreSQL/Redis prematurely. Repeat through actual deployed topology and establish realistic initial concurrency limits.
C. **Browser coverage** — main student journey passing does not mean entire application passed browser verification. Admin page, dashboard filters and Load-Code need direct exercise.

M14 closure condition: Resolve or explicitly defer every outstanding Product Specification item, finish F7, and record the deployed-stack test evidence.

## 3. M15-A: Approved — Proceed

Approve deployment of portal/ into /opt/labcheck-portal as labcheck-web, with `LABCHECK_EXEC_MODE=execd`, `execution_enabled=false`. Private production-topology deployment, not a public launch. Safeguards:
1. Preserve the existing skeleton: `sudo cp -a /opt/labcheck-portal /opt/labcheck-portal.backup-$(date +%Y%m%d-%H%M%S)` outside the new deployment directory before switching; preserve config/DB separately.
2. Release-based deployment: `/opt/labcheck-portal/releases/<commit>/`, `current -> releases/<commit>/`, `shared/{database,config,logs}` for atomic switching/rollback.
3. Restricted runtime: labcheck-web only; no Docker socket, no Docker group, no wildcard sudoers; only labcheck-execd socket; own persistent DB/config; separate dev/prod DBs.
4. Verify kill-switch independently (not env var alone): authenticated Run/Submit through deployed app returns maintenance response while disabled; restart app, confirm still disabled.
5. Keep private via SSH port forwarding; no public hostname/tunnel in M15-A.

M15-A acceptance tests: Deployment from commit 734f5b6; correct labcheck-web ownership; DB migration successful; existing data preserved; execd socket accessible; Docker socket inaccessible; execution disabled; authentication works; draft persistence works; main student workflow works; admin workflow tested; full deployed-stack load test; service restart successful; rollback tested. Do not overwrite skeleton or delete backup until new release verified.

## 4. What blocks M15-B public tunnel and pilot?

Two separate approvals: publicly exposing login/application, and allowing students to execute C programs (stricter).

M15-B.1 Before a publicly accessible hostname: complete M15-A verification; full-stack load/failure-recovery; complete F7; admin browser verification; verify login/invite/session expiry+revocation; verify CSRF+rate limits through deployed app; COOKIE_SECURE=true after HTTPS; verify HttpOnly/SameSite/server-side expiry; verify origin not reachable via unintended public interfaces; **configure Cloudflare Access before the tunnel route** (create Access application first; without it hostname is open to anyone; validate Access token at origin with Protect-with-Access). Tunnel uses outbound connections (no router forwarding). OWASP: Secure attribute + explicit session expiry for account cookies over HTTPS for the entire session.

M15-B.2 Before enabling student code execution: F1 compiler privilege separation closure; F2 trusted grading no-execution; F5 negative-case parity; F6 artifact race/reaping; F7 transport matrix; F8 concurrent hostile tests; F9 per-job process-limit isolation; 21/21+112/112 web grading; cross-student isolation + XSS; full-stack resource limits; emergency kill-switch tested externally; backup/restoration demonstrated.

## 5. Recommended initial pilot configuration

Students invited 10 · Simultaneous execution 2 initially · Max source 64 KiB · Max custom stdin 64 KiB · Bounded execution queue · Server-side session expiry · Admin kill-switch always available · Automated+tested backups · Execution disabled until release approval. Raise concurrency only after deployed-stack measurements. Separate limits for browsing/autosaving/running/submitting.

## 6. Is the deferred work acceptable?

F5/F7: Accept in M14, mandatory before public. F2 malicious-artifact test: Accept in M14, mandatory before release. F6 dirfd-walk: Accept deferral if reap-before-capture proven. Custom seccomp fork-block: Accept deferral subject to F8 stress evidence. F9: Add to M14, mandatory before public. Would not block M14 on dirfd/seccomp; would block public execution if F8 still permits destabilizing runtime/interfering with unrelated students/leaving untrusted processes.

## 7. Instructions / Required conditions and next actions

Record disposition in `docs/reviews/2026-12-13_gate_d2_chatgpt_review.md` (this file's canonical name per reviewer request). Mark F1–F4 fixed with residual verification evidence; F5/F7 mandatory M14; preserve F6 approach but prove cleanup barrier; keep fork-seccomp deferred + execute F8 stress matrix; add F9 explicit M14 test; keep execution_enabled=false; update PROJECT_STATUS/DECISIONS/M14 task board/disposition matrix; request Gemini independent review of F1–F4/F8–F9 incl. exact evidence; request another ChatGPT review after M14 release candidate; do not claim independent verification of commit 95b13fc — next packet must contain actual diff, credential snapshots, Docker inspection, syscall traces, test logs.

**Final decision:** Gate D2 Accepted with conditions — proceed to M14. M14 completion Pending. M15 deployment Pending. Public student execution Not approved. Retain Option B, preserve C engine, keep broker narrow, keep untrusted/trusted separation; do not weaken the boundary to save time on M14.

---

### M14 Release Candidate addendum (same response)

**Decision: APPROVE M15-A WITH CONDITIONS. M14: Substantially implemented, not formally closed. M15-B: Not approved for public exposure or student code execution.**

Accepted work: Gate B2 concurrency/persistence evidence; M14-A all-21 + 112 via portal API; differential fixtures + compiler-profile alignment; M14-B EXP12 + race barrier; M14-C auth/RBAC/CSRF/XSS + browser student journey; M14-D initial load/backup-restore/broker-restart evidence; D2 compiler privilege separation, capability checks, memory/swap limits, hostile hardening.

Outstanding M14 conditions: Complete F7 transport boundary testing; browser-test admin page, Load-Code, dashboard filters; complete full-stack load + failure-recovery after M15-A deployment; resolve/document synchronous-submit recovery; document or normalize COMPILE_ERROR per-test API representation; resolve Product Spec deviations (challenge switcher, password recovery strategy, admin export); update traceability matrix with evidence + owner-approved deferrals.

M15-A authorization: Proceed with deterministic private deployment of commit 734f5b6 under /opt/labcheck-portal as labcheck-web. Required controls: preserve skeleton + rollback backup; versioned releases + shared persistent config/data; LABCHECK_EXEC_MODE=execd; execution_enabled=false; private behind SSH forwarding; verify socket permissions + deny Docker socket; run deployed-topology tests; test restart and rollback.

M15-B blockers: Do not create unrestricted public hostname until deployed app passes authentication, session, CSRF, rate-limit, role, origin-isolation and full-stack reliability checks. Create Cloudflare Access application before Tunnel published route; keep execution disabled while validating public ingress. Do not enable public student execution until all F1–F9 conditions, grading parity, data isolation, XSS, backup/restore, monitoring and emergency shutdown checks are closed.

Reporting: record each condition in docs/TRACEABILITY.md, docs/PROJECT_STATUS.md, docs/reviews/ with exact command/output/diff/test result per closure. Do not claim independent ChatGPT source-code verification (evidence-summary review).

**My recommendation: Let Antigravity start M15-A now. It is the right next step because it will expose deployment-specific problems that cannot be found through isolated local API and socket tests. Keep the public tunnel and execution switch disabled until the remaining conditions are documented and independently reviewed.**
