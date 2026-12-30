# Gate D Review — ChatGPT (product/architecture co-reviewer)

- **Gate:** B/C/D retrospective (packet: `docs/reviews/M13_gate_d_review_request.md`)
- **Commit reviewed:** `b8d86a4` (evidence summary supplied in chat; reviewer had
  PRODUCT_SPEC + ADR-001 uploads in-thread, not the local-only Git diff)
- **Date:** 2026-12-13 · **Reviewer:** ChatGPT (`Lab Check Monitization Future Modules`)
- **Conversation:** https://chatgpt.com/c/6b1d4034-8774-83ee-b2ba-45cd00c686fb
- **Verdict:** **APPROVE WITH CONDITIONS** (Gate B/C provisional; Gate D conditions outstanding; proceed M14, do not enable production execution)
- **Capture method:** sent via owner's logged-in Chrome (browse), full response extracted 2026-12-13. Minor seam at Finding 1→2 from chunked extraction. Disposition: `docs/reviews/M13_gate_d_disposition.md`.

---

LabCheck independent architecture and engineering review
APPROVE WITH CONDITIONS

Gate B: provisionally approved. Gate C: provisionally approved. Gate D: substantial evidence reported, but requires code-level verification before final closure.

My recommendation is to proceed with M14, starting with generalization and release-quality testing. Do not enable production student execution yet.

The important distinction is that the reported implementation is architecturally strong, but I have not independently inspected commit b8d86a4, its source diff, or the complete M13_gate_d_review_request.md. The commit is local-only, and the review packet is inside the VM repository, which is not directly accessible to me in this conversation. I located and inspected the uploaded Product Specification, ADR-001 and Technical LLM handoff material. The verdict below is therefore an independent review of the evidence you supplied, not a claim that I executed the reported tests myself.

## 1. Overall assessment

Option B is the correct product direction for LabCheck.

It satisfies the central product requirement: first-year students should not need Linux, Vim or terminal knowledge to complete their practicals. It also preserves the C11 grading implementation instead of creating a separate Python grading system.

The two-stage execution boundary is especially important:

Stage 1 processes and executes untrusted student code.

Stage 2 compares captured results against trusted expected outputs.

The portal does not receive unrestricted Docker access.

The C CLI remains available as a regression reference.

These decisions align with the product specification's requirements around usability, grading integrity, data isolation and hidden-test protection.

The reported 21/21 challenge and 112/112 test result through the actual gVisor execution path is particularly encouraging.

However, a successful reference-solution run does not prove every failure classification, security boundary or adversarial execution scenario.

## 2. Findings
### A. Blocking before public student code execution

**Finding 1. GCC runs as container root with capabilities.** High severity · Fix required

Evidence: The report states that the worker compiles untrusted source as container-root with CAP_CHOWN, CAP_SETUID, CAP_SETGID, CAP_DAC_OVERRIDE and CAP_KILL, then drops the actual student program to UID/GID 10001.

This is the most important hardening issue I found.

There is an important distinction: gVisor capabilities are sandbox capabilities, not equivalent host-kernel capabilities. They do not directly grant the student container host-root authority. Nevertheless, GCC is processing attacker-controlled source code. A compiler vulnerability would give the attacker the privileges of the compiler process inside the sandbox.

There is an additional concern involving hidden input files. If the batch job directory contains multiple root-owned hidden .in files, a compiler running as root with CAP_DAC_OVERRIDE may read files that the actual student program cannot read. The reported 8/8 test checks for unreadable hidden paths do not establish that the privileged compiler itself cannot read those paths.

Impact: A privilege boundary is weaker than necessary, and the protection of hidden inputs depends on the exact mount and file-descriptor layout.

Required fix: Keep the trusted supervisor responsible for process management, input-file opening and cleanup. Execute GCC as an unprivileged UID with no capabilities. Give the compiler only its source file and its own temporary output directory. Never place all hidden input files in a filesystem directory accessible to the compiler. Feed each hidden input to its corresponding test process through a controlled inherited stdin file descriptor. Keep the final executable protected from student modification between test runs. The worker may retain the minimum privileges required for process supervision, but those privileges must not be inherited by GCC or student processes.

Verification tests: Confirm GCC's real/effective UID and GID are nonzero and match the intended unprivileged identity. Confirm all capability sets for GCC are zero. Use a deliberately malicious source file attempting to include or open another hidden input by path. Verify the compiler cannot read another test's input. Verify the student program cannot read another test's input except through its own stdin. Confirm the complete 112-case suite still passes.

**Finding 2. The trusted grading stage needs an explicit no-execution proof.** High severity · Evidence required

Evidence: The report describes sandbox-batch as Stage 1 and grade-batch as Stage 2. It states that expected outputs and artifacts are compared outside the sandbox. This is the correct architecture. It is also one of the most important boundaries in ADR-001. However, I cannot verify from the report alone that the Stage 2 implementation strictly performs comparison without invoking student-controlled executables.

Impact: If Stage 2 executes the student's binary or performs compilation in the trusted control plane, the separation becomes ineffective.

Required fix: Make the Stage 2 contract explicitly comparison-only. It should receive bounded captured stdout, stderr, execution metadata and output artifacts. It may read the trusted expected results, but must not compile or execute student code.

Verification tests: Review the grade-batch implementation and its call graph. Confirm no call path reaches execve, fork, compiler_compile() or student-process execution. Run it under process-execution tracing and confirm it does not spawn a process. Submit a malicious executable as an artifact and confirm the grader only treats it as data. Confirm hidden expected output never enters Stage 1 or student API responses.

**Finding 3. Capability-drop verification is incomplete in the reported evidence.** High severity · Evidence required

Evidence: The report confirms uid=10001 and CapEff=0. That is positive, but CapEff=0 alone is not a complete proof of privilege dropping.

Required fix: Verify and record the following for both GCC and the actual student executable: Uid, Gid, Groups, CapInh, CapPrm, CapEff, CapBnd, CapAmb, NoNewPrivs and Seccomp. Drop supplementary groups and capabilities before executing untrusted programs. Set no_new_privs and ensure the executable cannot acquire new capabilities.

Verification test: A sandbox probe records /proc/self/status, attempts privilege-changing operations, attempts setuid(0), and attempts to execute a setuid or file-capability binary. All prohibited operations must fail, while the trusted supervisor must remain functional. This finding is closely related to Finding 1. It should be closed in the same security-hardening change, not treated as an unrelated feature.

**Finding 4. The reported 23/23 hostile tests do not yet establish the complete resource boundary.** High severity · Configuration verification required

Evidence: The reported Docker invocation uses --memory=512m, but the description does not mention --memory-swap. Docker documents that when a positive memory limit is set without an explicit memory-swap limit, the container may use an additional amount of swap equal to its memory limit, if host swap is available. A 512 MiB memory limit could therefore permit up to 1 GiB combined memory and swap. The report also describes /work as a writable tmpfs without specifying its size or inode limit. Docker documents that tmpfs is charged against the container memory limit and allows explicit size and nr_inodes limits. Its default maximum size is based on host memory.

Required fix: Make the memory/swap policy explicit. If the intended maximum is 512 MiB total with no swap, configure `--memory=512m --memory-swap=512m`. Set explicit tmpfs size and inode limits for /work and /tmp, using values justified by the workload benchmarks. Do not change production limits blindly; test the resulting settings under gVisor.

Verification tests: Inspect the actual Docker container and cgroup memory settings. Verify the intended memory, swap, CPU and PID limits. Run memory allocation, tmpfs fill, file-count and output-flood probes. Verify only the affected job fails and the VM, Docker daemon, broker and portal remain healthy.

### B. Grading integrity and execution correctness

**Finding 5. The 112-case acceptance result is strong, but it is not yet a complete grading-parity proof.** High severity · Gate E required

Evidence: The report says all 21 canonical challenge bundles were accepted through execd and runsc, covering 112 cases in 6.5 seconds. That demonstrates that the reference solutions work through the new execution route. It does not necessarily demonstrate identical behavior for incorrect or hostile student programs. The Product Specification requires distinct handling of compile errors, runtime errors, timeout, output-limit violations, comparator behavior and file-output mismatches.

Required fix: Build a differential grading suite that compares the old C evaluator against the web execution pipeline. Include fixtures for: Correct reference solution. Wrong answer. Whitespace-only difference. Floating-point values inside and outside tolerance. Compile failure and GCC warning. Nonzero exit and signal termination. Infinite loop and CPU timeout. Output overflow. Binary output with embedded NUL and invalid UTF-8. Missing, incorrect and oversized output artifacts. SIGXFSZ and file-output restrictions. For each case, compare the status, passed test count, marks, comparator result and safe diagnostic classification.

Verification test: All expected outcomes must match the baseline evaluator. Produce a machine-readable parity report, with special handling for ATTEMPT_INFRA_ERROR so infrastructure failures are never incorrectly recorded as student failures.

**Finding 6. EXP12-Q01 artifact handling requires more than a symlink test.** High severity · Gate E required

Evidence: The report says encrypted.txt symlink rejection works and that artifact comparison is part of Stage 2. That is encouraging. The Product Specification requires the exact generated file to be present, and specifically calls out the no-trailing-newline requirement.

Required fix: Use a safe file-opening sequence based on a trusted directory file descriptor, openat() with O_NOFOLLOW and O_NONBLOCK, followed by fstat() to verify that the opened object is a regular file. Enforce an explicit artifact-size cap and read only a bounded amount. Do not rely on a separate lstat() followed by an ordinary open() when a filesystem race is possible.

Verification tests (artifact → expected): Correct regular file → Accepted; Incorrect contents → File mismatch; Missing file → File mismatch; Symlink → Rejected; FIFO → Rejected without blocking; Directory → Rejected; Oversized file → Bounded rejection; Correct bytes with trailing newline → Correctly distinguished from expected bytes. Also verify that an attacker cannot replace the artifact while the trusted grader is reading it.

**Finding 7. Output transport needs dedicated binary and size-boundary tests.** Medium severity · Gate E required

Evidence: Base64 encoding, bounded stdout/stderr and a reported 65,536-byte output limit are good design choices. However, the report does not provide the actual transport protocol framing or boundary-test evidence.

Required fix: Document the exact maximum decoded and encoded sizes for source, stdin, stdout, stderr and artifact data. Ensure the Unix socket client and broker handle partial reads/writes and reject oversized or malformed frames.

Verification tests: Empty output. A single NUL byte. Multiple embedded NUL bytes. Invalid UTF-8. Exactly the maximum allowed output. One byte over the maximum. Simultaneous full stdout and stderr. Truncated Base64 and malformed JSON. Interrupted socket transmission. Broker restart during a job. The API must report truncation honestly. It must not silently treat truncated output as a successful exact match.

**Finding 8. Fork-bomb containment is well investigated, but concurrent supervision needs proof.** Medium severity · Gate M14 required

Evidence: The report documents a real gVisor-specific issue: hitting the PID ceiling caused the sentry to die instead of producing the expected EAGAIN behavior. The implementation now uses RLIMIT_NPROC=32, a /proc supervisor and a container PID ceiling. The choice of an unprivileged real UID is important: on Linux, RLIMIT_NPROC counts processes and threads belonging to the real UID. It is not enforced for real UID 0 or processes holding CAP_SYS_ADMIN or CAP_SYS_RESOURCE.

Required fix: Keep the student process unprivileged and preserve the outer container PID cap. Ensure the polling supervisor's failure, timeout or unexpected exit triggers complete sandbox cleanup and an infrastructure error rather than an accepted result. The current report describes a bounded polling race, but does not prove behavior under several simultaneous hostile jobs.

Verification tests: Run three concurrent fork-bomb jobs, alongside one normal compile/run job. Verify: Each hostile job terminates within the wall-time bound. The normal job receives fair execution. The broker remains responsive. No leftover containers or processes remain. No host-level process exhaustion occurs. Every interrupted job is classified correctly. Also add tests for double-fork, setsid(), process-group escape and ignored/caught SIGXCPU. A CPU-time soft limit can deliver SIGXCPU repeatedly before the hard limit finally sends SIGKILL, so the external wall-time supervisor must remain authoritative.

### C. Product correctness and student usability

**Finding 9. Four portal tests are not sufficient evidence for the claimed product completeness.** High severity · M14 release gate

Evidence: The reported portal test count is only 4/4. The report says authentication, autosave, history, dashboard, admin and editor functionality have been implemented, but the supplied summary does not include a feature-to-test matrix or browser test results. The Product Specification is much broader than a backend health check. It defines student workflows, progress, drafts, grading, feedback, history, administration and help.

Required fix: Add a traceability matrix connecting every acceptance criterion in PRODUCT_SPEC.md to an implemented component and an automated or manual verification. At minimum, run these browser workflows: Invitation and registration; Login/logout; Dashboard; Challenge navigation; Problem pane; Code editor; Autosave (survives refresh and server restart); Run (no graded attempt recorded); Submit (durable attempt); Feedback; Attempt history; Help; Admin. Use Playwright for repeatable end-to-end tests. Four backend tests can remain useful smoke tests, but they cannot serve as the complete release suite.

**Finding 10. Security of student-generated output and compiler diagnostics needs explicit XSS evidence.** High severity · Release blocker until verified

Evidence: GCC diagnostics can contain source code supplied by students. Standard output and stderr are also attacker-controlled. The Product Specification explicitly requires rendering these fields using textContent or safely escaped templates rather than innerHTML.

Required fix: Audit every frontend rendering path for: Compiler diagnostics. stdout and stderr. Artifact previews. Problem titles and provenance. Student display names. Admin audit-log metadata. Use safe DOM text insertion or an auto-escaping rendering mechanism. Do not place untrusted content into HTML, CSS or script contexts.

Verification test: Submit source and output containing HTML elements, <script> tags, event handlers and SVG payloads. Verify that both student and administrator views display them as inert text. Use an automated browser assertion that no unexpected script executed.

**Finding 11. Account isolation and atomic attempt creation need a dedicated concurrency suite.** High severity · M14 release gate

Evidence: SQLite WAL, single Uvicorn worker and server-stored sessions are reasonable choices for this single-VM design. The Product Specification also requires per-user draft ownership, immutable attempt history and protection against duplicate submission races. The Technical LLM additionally recommended: UNIQUE(user_id, challenge_id, attempt_no). BEGIN IMMEDIATE for attempt-number allocation. An active-job lock per user. I agree with those safeguards.

Required fix: Verify the database schema and every read/write query against authenticated ownership. Ensure an attempt number is allocated atomically with the job reservation. Do not assume that disabling a frontend button prevents duplicate submissions.

Verification tests: Two students must not read or modify each other's drafts or attempts. Student A must not access Student B's data by changing a URL or API ID. Two simultaneous submissions for the same student and challenge must not allocate duplicate attempt numbers. A failed infrastructure job must not corrupt or consume an ordinary graded attempt. Stale drafts must not silently overwrite newer server versions. Logout must revoke access to all authenticated APIs. Test the same behaviors after an application restart.

**Finding 12. The admin console must be validated as a separate security boundary.** High severity · M14 release gate

Evidence: An admin console and execution kill-switch are reported as implemented. However, no admin test results or actual route-level evidence are included in the review summary. The Product Specification requires server-side role checks, invitation management, user revocation, system health, audit records and a persistent execution kill-switch.

Required fix and tests: Confirm every /api/admin/* endpoint checks the role on the server. Confirm students cannot become administrators by changing client-side data. Test invite expiry, use limits, revocation and repeated redemption. Test account disabling and immediate session revocation. Confirm the kill-switch remains disabled across service restarts. Confirm execution requests fail with the correct maintenance response while disabled. Confirm audit records identify the administrator, action, target and time. Confirm CSV/JSON exports exclude password hashes and session tokens.

**Finding 13. The product needs a formal beginner-usability acceptance test.** Medium severity · M14 quality gate

The architecture is beginner-friendly, but the reported implementation needs to prove that it is also understandable. I want to see a real user complete a challenge without knowing: Linux commands. Vim modes. GCC invocation. File paths. How to manually interpret a raw process exit status. The product should explain the question, sample input, expected output, compilation errors and failed test in plain language. Test at the specified desktop width of at least 1024 pixels, and at 375-pixel mobile width for review and progress functionality. Verify keyboard navigation, focus visibility, form labels and error announcements. These are explicit product requirements, not decorative improvements. Do not count a page as complete just because it renders.

## 3. Recommended implementation plan

M14-A: Generalize all 21 challenges — verify actual web API/UI per challenge incl. wording, I/O contracts, samples, limits, comparator, Run/Submit. Closure: 21/21 coverage, 112/112, per-challenge report, differential vs original C evaluator.
M14-B: Complete EXP12 and academic integrity — encrypted.txt exact comparator, no-trailing-newline, binary data, symlinks, FIFOs, size bounds; attempt history; hidden-test isolation. Closure: EXP12 browser E2E + hostile artifact tests + proof hidden expected results never reach student responses.
M14-C: Finish administration and product security — invites, account management, RBAC, audit logs, kill-switch, CSRF, rate limits, safe rendering, autosave conflicts, account isolation. Closure: admin/student role matrix, two-user isolation, XSS test, duplicate-submit race test, full Playwright journeys.
M14-D: Reliability, load testing and recovery — simultaneous workers, concurrent readers/editors, WAL behavior, failure recovery, cleanup, disk, backup restoration. Closure: load report (p50/p95/p99, errors, RAM/CPU, queue), tested backup/restore, zero orphan jobs after failure.
M15-A: Deployment and hardening — deterministic deployment, systemd hardening, DB migration, secrets, Nginx/runtime config. Closure: fresh deploy from docs, health checks, restart recovery, rollback test.
M15-B: Domain, HTTPS and secure ingress — Cloudflare Tunnel, DNS, TLS, secure cookies, security headers, rate limits, external connectivity tests. Closure: external HTTPS validation, authenticated access test, proof origin not directly exposed.
M15-C: Controlled student launch — invite first small cohort, semaphore at benchmarked capacity, monitor, emergency shutdown retained. Closure: external student tests, admin recovery drill, working backups, incident/rollback procedure.

M14 performance targets (initial): concurrent browsing/draft-saving 10→25→50 staged; concurrent execution 1→2→3; queue saturation bounded+honest; portal restart during active jobs; DB backup/restore. Record p50/p95/p99, error rates, RAM/CPU, DB lock events, queue waits. Only advertise measured capacity.

## 4. Conditions before public student execution

Compiler privilege separation — GCC and student process run unprivileged with verified empty capability sets. Hidden-test confidentiality — no expected outputs or other students' data mounted in Stage 1. Trusted grading — Stage 2 comparisons only, never executes student code. Sandbox containment — hostile tests pass incl. concurrent fork bombs and filesystem attacks. Resource enforcement — explicit memory, swap, CPU, PID, filesystem and output limits verified. Grading fidelity — all 21/112 pass with negative-case parity. Web security — auth, CSRF, XSS, RBAC, session revocation, cross-student isolation tested. Reliability — backup/restore, kill-switch, monitoring, cleanup tested. Deployment — HTTPS, secure ingress, secrets management, rollback verified. Production execution must remain disabled until these conditions are independently closed.

## 5. Final gate decision
APPROVE WITH CONDITIONS — Proceed with M14. Do not consider the public execution release approved.
Gate B (C worker + vertical slice): Provisionally approved — design and C-core reuse sound; exact diffs + expanded tests still require inspection.
Gate C (Sandbox design): Provisionally approved — gVisor systrap sensible in Hyper-V.
Gate D (Sandbox evidence): Conditions outstanding — 23/23 hostile + performance substantial; compiler privilege separation, Stage 2 verification, resource configuration and source-level audit remain outstanding.
M14: Proceed. M15: Not approved yet.

## 6. What I need Antigravity to do with this review
Save as docs/reviews/M13_gate_d_chatgpt_review.md (done — this file). Create disposition table: Findings 1–4 fix-or-prove before enabling execution; 5–8 complete grading/sandbox validation; 9–13 complete M14 product/security acceptance; M14 plan in sequence above; M15 only after release gates close. Every closure requires a test result or inspection artifact, not just code change.

Review limitation: could not directly access local-only commit b8d86a4 or the in-repo packet; verdict based on supplied evidence + uploaded PRODUCT_SPEC/ADR-001. For final code-level review provide `git status --short`, `git show --stat --oneline b8d86a4`, `git diff b8d86a4^ b8d86a4`, worker drop code, Docker invocation, broker validation, grade-batch implementation, test sources and full test output.

Direction: Freeze Option B architecture, fix the privileged compiler issue, complete M14, measure the real platform. Do not spend time expanding the old terminal prototype.
