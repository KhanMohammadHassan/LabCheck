# Gate D2 Re-review — ChatGPT (product/architecture co-reviewer)

- **Gate:** D2 re-review of commit `95b13fc` (evidence summary supplied in chat + in-thread PRODUCT_SPEC/ADR uploads; reviewer had not inspected the local-only diff — see scope limitation in text)
- **Date:** 2026-12-13 · **Reviewer:** ChatGPT (`Lab Check Monitization Future Modules`)
- **Conversation:** https://chatgpt.com/c/6b1d4034-8774-83ee-b2ba-45cd00c686fb
- **Verdict:** **APPROVE WITH CONDITIONS** — D2 accepted, proceed to M14, public execution not approved
- **Capture method:** owner's logged-in Chrome (browse), full response extracted 2026-12-13 (chunked innerText; tables flattened).

---

LabCheck Gate D2 independent re-review
APPROVE WITH CONDITIONS

Decision: Accept the D2 hardening work as sufficient to proceed into M14. Keep execution disabled. Do not authorize public student execution yet.

The new evidence materially improves the security posture. In particular, compiler privilege separation, verification of student-process credentials, explicit memory/swap limits, and concurrent hostile-workload testing address the most serious concerns from my previous review.

I also agree with retaining the two-stage execution/grading architecture.

Review scope limitation: Commit 95b13fc and docs/reports/2026-12-13_gate_d2_hardening.md are local to your VM. I have reviewed the detailed evidence in your message, but have not independently inspected those source files or rerun the commands. The decisions below are therefore evidence-conditioned, not a source-code audit.

## 1. Updated verdict per gate

| Gate | Updated verdict | Decision |
|---|---|---|
| B: C worker and vertical slice | APPROVE WITH CONDITIONS | Architecture accepted; M14 grading/API verification remains |
| C: Sandbox design and feasibility | APPROVE | gVisor systrap validated on the actual Hyper-V environment |
| D1: Initial sandbox qualification | Superseded by D2 | Earlier findings addressed or dispositioned |
| D2: Security hardening | APPROVE WITH CONDITIONS | F1–F4 substantially closed; residual tests assigned to M14 |
| M14 | Approved to proceed | Full product and release validation still required |
| M15 | Not approved | Production deployment and public execution remain gated |

The systrap choice is appropriate for this VM. gVisor documents systrap as suitable when operating inside a VM, using seccomp signal trapping to intercept system calls.

## 2. F1–F4: Did the fixes close my previous findings?

**F1 · Compiler isolation — Conditionally closed.** GCC now runs as UID/GID 10002, with empty effective, permitted and inheritable capabilities, no supplementary groups, NoNewPrivs=1, and seccomp filtering. Its source copy is in a separate compiler-owned directory, and it cannot traverse /job. This is a substantial correction. The /job/inputs/02.in include probe and binary .incbin probe address the original hidden-input concern directly. One remaining verification: GCC is a compiler driver. It can launch cc1, assembler, collect2 and linker processes. The report describes the real GCC child, but I need the complete descendant process tree's privilege evidence, not just the initial compiler child. Required closure test: Record credentials, capabilities, groups, NoNewPrivs and seccomp for every compiler descendant. Confirm no inherited file descriptor provides access to hidden inputs. Confirm compiler output cannot overwrite trusted staging or another test's files. Repeat the hidden-input access probes. This is a targeted verification, not a request to redesign F1.

**F2 · Stage-2 no-execution — Conditionally closed.** Exactly one execve while the grader accepted EXP04-Q02 8/8 is strong evidence that Stage 2 does not launch additional executables. Two additional checks are appropriate: Trace execveat as well as execve, using process-related syscall tracing. Inspect the Stage-2 call graph to prove it performs only trusted comparison and artifact parsing. The malicious-artifact-as-data test can remain in M14, as long as the actual Stage-2 no-execution guarantee is established. Required test: Feed a malicious-looking executable artifact to Stage 2, then verify it treats the contents purely as bytes and never executes it.

**F3 · Process credential and capability isolation — Closed on evidence.** Both GCC and student processes now have explicit credential-drop evidence: GCC UID/GID 10002; Student UID/GID 10001; Empty supplementary groups; Empty effective, permitted, inheritable and ambient capability sets; NoNewPrivs=1; Seccomp mode 2; Verified real, effective and saved IDs; setuid(0) fails. Regarding CapBnd: I accept retaining 0xe3 provisionally. A nonempty bounding set does not by itself grant those capabilities. With permitted and inheritable sets empty and NoNewPrivs=1, an ordinary execve cannot gain privilege through setuid/setgid bits or file capabilities. Dropping CapBnd to zero for student processes would be additional defence in depth, but I do not require that as a D2 blocker based on the evidence supplied.

**F4 · Memory, swap and tmpfs limits — Closed on evidence.** Docker defines --memory-swap as the combined memory and swap ceiling. Setting it equal to --memory disables container swap. The reported configuration therefore addresses my earlier concern. (Verified: Memory 512 MiB, Memory+swap 512 MiB, CPUs 1, PID limit 512, /work 128 MiB/16k inodes, /tmp 32 MiB/4k inodes.) Remaining M14 evidence: Record effective cgroup limits alongside Docker inspection, and include tmpfs exhaustion in the concurrent resource-pressure test.

**F1–F4 conclusion:** The substantive fixes are accepted. F1 and F2 retain narrowly scoped verification tasks. They do not need to prevent M14 implementation, but their final evidence must be included in the M14 security closure record.

## 3. F5–F8: Grading and residual sandbox work

**F5 Negative-case parity — Open · M14 requirement (mandatory).** Accept deferring the full differential negative-case matrix to M14. Required cases: Wrong answer; Exact vs whitespace-normalized; float tolerance boundaries; compiler failure; signal crash/nonzero exit; CPU timeout; output-limit violation; file-output mismatch; ATTEMPT_INFRA_ERROR. Closure: machine-readable comparison baseline C evaluator vs web-pipeline (status, marks, comparator). Infra-error path must never penalize/consume an ordinary graded attempt.

**F6 Artifact capture and dirfd-walk deferral — Deferral accepted with conditions.** Accept reasoning conditional on reap-before-capture being a real synchronization barrier, not merely a successful signal-send. Required M14 tests: setsid() background child repeatedly replacing encrypted.txt while main exits; supervisor terminates+reaps every descendant; capture starts only after no untrusted writer remains; O_NOFOLLOW|O_NONBLOCK open; type + dev/ino verify; symlink/FIFO/directory/replacement-race repeats. If pass, present implementation acceptable; dirfd-walk optional hardening.

**F7 Binary/transport boundary matrix — Open · M14 requirement (mandatory before release).** Required: empty output; embedded NUL preserved; invalid UTF-8 transported; exactly 65,536 bytes; 65,537 bounded reject/truncate; simultaneous stdout/stderr flood independent limits; malformed JSON + truncated Base64 clean protocol rejection; partial socket write correct framing or explicit failure; interrupted connection infra-error+cleanup. API must distinguish bounded/truncated from complete successful comparison.

**F8 Fork-bomb supervision — Substantially addressed.** Accept deferring custom fork-blocking seccomp (filter blocking wrong clones could break legit compiler/runtime). Current combination (unprivileged UID, RLIMIT_NPROC=32, task-count supervisor, pg cleanup, PID ceiling, gVisor, hostile concurrent tests, fail-closed infra) defensible for next stage. Required M14 evidence: high-rate repeated fork/thread probes; 3 simultaneous hostile + 1 benign; peak process count + peak memory per container; sentry termination classification if occurs; no hostile task remains after cleanup; broker+unrelated jobs continue; zero leftovers. Note: external wall-time supervisor must remain authoritative over SIGXCPU soft-limit repeats.

**Additional finding F9: Per-job process-limit isolation must be proven.** Linux RLIMIT_NPROC counts processes/threads of the real UID, not intrinsically per-container. If different sandboxes map UID 10001 to same host real UID in same host user namespace, the limit may be shared across jobs. Run multiple concurrent jobs, inspect UID mappings, verify one sandbox exhausting RLIMIT_NPROC cannot fail an unrelated student's fork/thread creation. If shared, decide per-job UID/userns separation or rely on per-container PID limits+supervisors; document+test selected policy. Mandatory before public execution.

## 4. What remains blocking M14 completion?

Accepted deferred work must all close before M14 declared complete:
- Gate A Academic grading integrity: F5 differential parity; all 21 challenges via actual web API; 112 cases via actual web submission path; F7 transport matrix; EXP12 preview + attack matrix; F2 execveat + malicious-artifact-as-data.
- Gate B Student application: traceability matrix; dashboard/navigation; question/I-O/sample display; editor+starter; autosave/local recovery/conflicts; Run sample/custom; Submit+per-test feedback; immutable history; beginner GCC explanations + Help.
- Gate C Application security/administration: auth, invite expiry/revocation, Argon2id+CSRF, per-endpoint role enforcement, two-student isolation, atomic attempt allocation + duplicate-submit handling, XSS tests, persistent kill-switch, audit logs, account disabling, session revocation.
- Gate D Reliability/operations: F1 compiler-descendant verification; F4 effective cgroup+tmpfs verification; F6 race/reaping barrier tests; F8 concurrent stress + sentry-failure tests; F9 per-job NPROC isolation test; measured reader/editor/execution capacity; DB backup+restore; restart/failure-recovery; no orphaned containers/processes/artifacts.
Important: test the actual web path end-to-end (browser → FastAPI → DB+queue → execd→gVisor Stage 1 → Stage 2 → history/marks/feedback); worker-only 112/112 does not prove the student-facing flow, and no hidden expected answer may escape via API/UI.

## 5. What blocks M15 public execution?

M14 complete; Sandbox approval (F1–F9 resolved or explicitly accepted); execution kill-switch disabled-by-default + persists over restart; authentication (invites, rate limits, revocation, CSRF); HTTPS (secure cookies, verified TLS); ingress security (no directly exposed Docker/broker/backend ports); data protection (backup/restore/retention/recovery documented); operations (logs, alerts, monitoring, incident procedure); rollback (known-good release + DB recovery path); explicit owner release approval. First cohort: restricted invitation window, conservative measured concurrency, separate limits for browsing/autosaving/running/submitting.

## 6. Is the deferred work acceptable?

F5/F7: Accept in M14, mandatory before public. F2 malicious-artifact test: Accept in M14, mandatory before release. F6 dirfd-walk: Accept deferral if reap-before-capture proven. Custom seccomp fork-block: Accept deferral subject to F8 stress evidence. F9 UID/NPROC isolation: Add to M14, mandatory before public. Would not block M14 on full dirfd or fork-seccomp; would block public execution if F8 still permits destabilizing runtime/interfering with unrelated students/leaving untrusted processes.

## 7. Required conditions and next actions

Record disposition in docs/reviews/2026-12-13_gate_d2_chatgpt_review.md (this file). Mark F1–F4 fixed with residual verification evidence; F5/F7 mandatory M14; preserve F6 approach but prove cleanup barrier; keep seccomp deferred + execute F8 stress matrix; add F9 explicit M14 test; keep execution_enabled=false; update PROJECT_STATUS/DECISIONS/M14 task board/disposition matrix; request Gemini independent review of F1–F4/F8–F9 incl. exact evidence; request another ChatGPT review after M14 release candidate; do not report independent verification of commit 95b13fc — next packet must contain actual source diff, credential snapshots, Docker inspection, syscall traces, test logs.

**Final decision:** Gate D2 Accepted with conditions — proceed to M14. M14 completion pending. M15 pending. Public student execution not approved. Retain Option B, preserve C engine, keep broker narrow, keep untrusted/trusted separation; do not weaken the boundary to save time on M14.
