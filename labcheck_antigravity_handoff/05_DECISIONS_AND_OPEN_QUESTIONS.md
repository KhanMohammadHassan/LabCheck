# 5. Decisions, Known Gaps, and First Actions

## 5.1 Decisions already made by the owner

- The goal is the **complete LabCheck deliverable**, not merely the quickest public beta.
- The product must be very easy for other students to use.
- Antigravity is now the primary implementation agent.
- ChatGPT and a Technical LLM will guide, debug, and independently review the work.
- A small invite-only student cohort may be used later for controlled acceptance testing, but this does not replace the complete-product goal.
- Preserve the existing C practical project and its academic scope.

## 5.2 Known gaps

- The current homepage is a prototype, not a complete student application.
- No authentication or invitation system exists.
- No student dashboard, experiment workflow, browser code editor, or complete browser-native run/submit UX exists.
- No verified persistent per-student storage design exists.
- Current Docker session storage is ephemeral because `user_data` is a tmpfs mount.
- No confirmed gVisor/runsc installation or hostile-code isolation test exists.
- The session template supports ttyd base paths but there is no verified dynamic session controller/API integration.
- A privileged helper script and sudoers rule were drafted in chat but were not confirmed installed. Do not assume they exist.
- No domain, HTTPS, Cloudflare Tunnel, public launch, monitoring, or backup/restore runbook is confirmed.
- The VM IP is DHCP-assigned and may change.
- The initial portal has no login protection. Keep it private behind SSH until access control and release gates are complete.

## 5.3 First actions for Antigravity

### Action 1: Reconcile actual state

Run and record:

```bash
hostnamectl
hostname -I
free -h
df -h /
 nproc
cd /home/labadmin/LabCheck && git status --short --branch
cd /home/labadmin/LabCheck && git log -5 --oneline
cd /home/labadmin/LabCheck && find . -maxdepth 2 -type f | sort | head -300
sudo systemctl is-active labcheck-portal nginx docker
sudo systemctl cat --no-pager labcheck-portal.service
sudo systemctl cat --no-pager 'labcheck-session@.service'
sudo ls -la /etc/labcheck/sessions /etc/nginx/labcheck-sessions
sudo ls -l /usr/local/sbin/labcheck-sessionctl /etc/sudoers.d/labcheck-web-sessionctl 2>&1 || true
sudo docker images
sudo docker ps -a
```

Correct any obvious command typo (`nproc` should be run without a leading space if copied into a shell that treats it oddly).

Also inspect the actual repository files, Makefile, Dockerfile, `.dockerignore`, challenge inventory, tests, and README. Check whether the Dockerfile and portal files are tracked, ignored, or untracked. Do not assume the last `git status` still applies.

### Action 2: Create a safe working branch and baseline record

- Check the current branch and working-tree changes.
- Preserve uncommitted work; do not reset or clean the repository.
- Create a feature branch for platform work if the working tree allows it.
- Capture baseline build/test output in a dated local report.
- Confirm the 21 challenge bundles and 112 evaluation cases.

### Action 3: Write the Product Architecture Decision Record

Compare:

- Existing ncurses/Vim UI over ttyd.
- Browser-native workspace reusing the C engine/evaluator.

Score each for student usability, code reuse, time, reliability, security, persistence, deployment, and ongoing maintenance. Make a recommendation and have the Technical LLM review it before major architectural commitment.

### Action 4: Establish complete product specification

Write user stories and acceptance criteria for:

- Student sign-in/invitation.
- Dashboard and progress.
- Experiment/challenge navigation.
- Problem statement and I/O instructions.
- Code editing and autosave.
- Compile/run/submit.
- Evaluation feedback and attempt history.
- Session recovery and sign-out.
- Admin/instructor controls.
- Security, retention, and support.

### Action 5: Implement in vertical slices

Build a thin, complete path end-to-end before expanding all screens. Example: one existing challenge can be opened, edited, compiled, evaluated, persisted, resumed, and reviewed through the browser. Then generalize across all 21 challenges. The actual product must eventually cover all 12 experiments and 21 challenges.

## 5.4 Questions to resolve from repository/evidence, not guess

- Where is the canonical `LabCheck_Official_Challenge_Inventory_v0.1.md` file, and what is its exact five-tier precedence policy?
- What branch/commit is currently checked out on the VM?
- Are Dockerfile and portal files tracked in Git or only present on the VM?
- Does the current evaluator expose a clean reusable API, or does it assume local TTY/process state?
- Which data structures/records currently persist attempts, and how are they versioned?
- What are the actual college/instructor requirements for authentication and student identity? Do not invent institutional integrations.
- Is this intended for one class/college or broader use? Initial architecture should avoid hard-coding one cohort if it can be done cheaply.
- What domain/hosting budget is approved? Do not purchase or subscribe without explicit approval.

## 5.5 Status reporting template

After each working block, report:

- **Completed:** Exact files/features changed.
- **Evidence:** Commands, automated test counts, browser checks, screenshots where useful.
- **Security/data impact:** Any new privilege, exposure, data migration, or isolation change.
- **Remaining:** Concrete next tasks.
- **Blockers/decisions:** Only issues that genuinely require the owner's decision.

Update this document and `02_VERIFIED_CURRENT_STATE.md` whenever the system state changes materially.

## 5.6 Reconciliation Update (2026-12-12)

- **Resolved from repository & VM inspection:**
  - Checked out `main` (`4647dc5`), created working branch `feat/web-platform` preserving all untracked files.
  - `Dockerfile`, `.dockerignore`, and `labcheck_antigravity_handoff/` are untracked in Git; `/opt/labcheck-portal` lives outside the repo (`0750 labcheck-web:labcheck-web`).
  - `src/challenge.c`, `src/compiler.c`, `src/process_runner.c`, and `src/evaluator.c` are cleanly decoupled from `<ncurses.h>`/TTY and reusable via a thin JSON worker binary (`CORE_OBJS`), though `process_runner` alone is not a kernel sandbox.
  - `src/storage.c` currently stores a single overwritten `submissions/<ID>.c` file and an unversioned 9-column `attempts.tsv` without user IDs, source snapshots, or per-test details.
  - Baseline report written to `docs/reports/2026-12-12_baseline_reconciliation.md`.
  - Product ADR written to `docs/ADR-001-product-architecture.md` (recommends Option B: browser-native workspace reusing C core + isolated sandbox; ready for Technical LLM review).
  - Full product specification written to `docs/PRODUCT_SPEC.md`.
- **Unresolved / Needs Owner Action or Input:**
  1. `LabCheck_Official_Challenge_Inventory_v0.1.md` (and `v0.2.1` amendment / I/O contracts doc) is missing from the repo and VM; restore before any challenge-content changes (`data/challenges/` untouched).
  2. Audit/remove `/etc/sudoers.d/labcheck-web-sessionctl` and `/usr/local/sbin/labcheck-sessionctl` (root-owned, present on disk despite earlier handoff note).
  3. Clarify college/cohort identity fields, single vs. multi-cohort scoping, domain/budget for M15, and privileged VM workflow for `/opt/labcheck-portal`, Docker, and `runsc`.
