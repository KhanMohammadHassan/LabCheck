# LabCheck Web Platform — Complete Product Specification

**Version:** 0.1 (Pre-Implementation Specification — Pending ADR-001 & Owner Decision Sign-Off)  
**Date:** 2026-12-12  
**Target Audience:** First-year engineering students (`FE1VSEC1` C Programming for Problem Solving, zero assumed Linux/Vim knowledge) and course instructors/administrators.

---

## 1. Product Principles & Non-Functional Requirements

- **Zero Linux / Vim prerequisite:** Every core workflow (reading problems, writing C code, testing custom inputs, submitting, inspecting diagnostics, and viewing progress) works entirely in a modern desktop/laptop browser (`>= 1024px` optimized split workspace, readable/navigable down to `375px` mobile screens for reviewing problems and progress).
- **Academic integrity & scope lock:** Preserve all `12` experiments, `21` challenges, and `112` evaluation test cases (`data/challenges/`). Preserve verbatim **Official Question** text independently from the **LabCheck I/O Contract** and **Source & Provenance Note**. Never expose `reference.c` or hidden `tests/*.out` / `tests/*.files` to student roles.
- **One primary action per view/panel:** Clear visual hierarchy, no decorative/fake buttons, honest status badges, accessible keyboard navigation (`Tab`, visible focus rings, `ARIA` labels, sufficient contrast), and helpful empty/loading/error/timeout/offline states.
- **Data durability & isolation:** No student can read, overwrite, or execute against another student's workspace, drafts, submissions, or session state.

---

## 2. Functional Specifications: User Stories & Acceptance Criteria

### 2.1 Student Sign-In & Invitation

**User Stories:**
- As an invited student, I want to activate my account with an invite link or code and create a password so I can access LabCheck safely without requesting manual server accounts.
- As a returning student, I want to sign in with my email/username and password and stay signed in reliably for my lab session.

**Acceptance Criteria:**
1. Unauthenticated users visiting `/` see a clear welcome/sign-in landing view (no access to workspace APIs or other students' data).
2. Registration is **invite-gated** (open public self-signup disabled by default unless an instructor enables an invite code/batch invite).
3. Invite tokens have an expiry timestamp, max use count (single-use personal invite OR cohort batch code with explicit quota), and can be revoked by an admin.
4. Passwords are hashed using Argon2id (or scrypt/bcrypt) with minimum length >= 10 characters and common-password/username checks; plaintext passwords are never logged.
5. Login, invite redemption, and password-change endpoints enforce IP + account rate limiting and return generic errors (`Invalid credentials`) without enumerating accounts.
6. Sessions use `HttpOnly`, `SameSite=Lax`, `Secure` (under HTTPS) opaque server-stored tokens (hashed in DB) with sliding/absolute expiration and CSRF protection on all state-changing `POST`/`PUT`/`PATCH`/`DELETE` requests.
7. *(Open decision — see Section 5)* Confirm whether students identify by college roll number + email + display name, and whether cohort/batch scoping is needed from Day 1.

---

### 2.2 Student Dashboard & Progress

**User Stories:**
- As a student, I want to see which of the 12 experiments and 21 challenges I have completed, partially solved, or not started, along with my overall practice score (`0–210`), so I know what to work on next.
- As a student, I want a clear "Continue where I left off" action so I can resume immediately.

**Acceptance Criteria:**
1. Dashboard displays live DB-backed summary metrics: `Solved` (`N / 21`), `Experiments Completed` (`M / 12`), `Total Best Practice Marks` (`X.XX / 210` — explicitly labeled as LabCheck internal practice marks, distinct from official college rubric marks), and `Recent Activity`.
2. Experiments `1–12` render in strict numeric syllabus order (`EXP01-Q01` .. `EXP12-Q01`), grouped by experiment with per-challenge status pills (`Not Started`, `Draft Saved`, `Compile Error`, `Failed`, `Partial`, `Accepted`) and best/latest score.
3. Clicking any challenge opens its workspace; if a student has an active draft or recent attempt, a "Resume <Challenge ID>" CTA takes them directly there.
4. Filter/search bar lets students filter by status (`All`, `Remaining`, `Accepted`) or search by experiment/title without page reload errors.

---

### 2.3 Experiment / Challenge Navigation

**User Stories:**
- As a student, I want to switch cleanly between challenges in an experiment (e.g., `2.1` through `2.4`) or jump back to the dashboard without losing unsaved edits.

**Acceptance Criteria:**
1. Workspace header shows breadcrumb (`Dashboard > Experiment N > Q N.M — Title`), current save state (`Saved`, `Saving...`, `Unsaved changes`), and a challenge switcher dropdown/drawer.
2. Navigating away with unsaved server-pending edits flushes an immediate autosave (or warns if offline so code is preserved locally in `localStorage`).
3. Only active/enabled challenges in `data/challenges/` are listed; invalid challenge IDs return `404` cleanly without exposing stack traces.

---

### 2.4 Problem Statement & I/O Instructions

**User Stories:**
- As a student, I want to read the exact professor question separately from the automated I/O format, constraints, samples, and special file requirements (like `encrypted.txt` in Experiment 12) so I don't fail tests due to formatting misunderstandings.

**Acceptance Criteria:**
1. Problem pane cleanly parses and renders distinct, clearly labeled sections from `problem.txt` and `meta.cfg`:
   - **Official Question** (verbatim professor/syllabus wording)
   - **LabCheck I/O Contract** (task, input format, constraints, output format, comparator hint e.g. `Exact match` / `Whitespace-normalized` / `Float tolerance ±0.01`, and declared output file notice for `EXP12-Q01`)
   - **Sample Cases** (`samples/01.in` and `samples/01.out` rendered in copyable monospace blocks, clearly noting empty stdin when `01.in` is empty)
   - **Source & Provenance Note** (collapsible secondary panel from `source_note.txt` so it doesn't clutter beginners)
2. Student-facing API endpoints **never** return `reference.c`, hidden `tests/*.in`, `tests/*.out`, or `tests/*.files` contents.
3. For `EXP12-Q01` (`stdout_files`), UI explicitly highlights that the program must create `encrypted.txt` in the current working directory with no trailing newline.

---

### 2.5 Code Editing & Autosave

**User Stories:**
- As a beginner student, I want a clean starter C template (`#include <stdio.h>`, `int main(void)`), syntax highlighting, line numbers, auto-indentation, and automatic saving so I never lose code if my browser closes.

**Acceptance Criteria:**
1. Opening an unattempted challenge initializes the editor with a clean minimal C11 starter template (safe generic `#include <stdio.h>` + `int main(void)` stub, never leaking `reference.c`) unless the student already has a saved draft or submission.
2. Editor provides C syntax highlighting, line numbers, bracket matching, configurable font size, Tab -> 4 spaces, and keyboard-accessible toolbar actions (`Run`, `Submit`, `Reset to Starter`, `Download .c`).
3. **Two-tier autosave:**
   - Instant local backup in browser `localStorage` keyed by `(user_id, challenge_id)` on every edit.
   - Debounced server persistence (`PUT /api/challenges/{id}/draft`) after ~1.5 s of idle typing (and on `Ctrl+S` / `Cmd+S` / blur), bounded to max source size (`64 KiB` matching `LABCHECK_TEXT_FILE_MAX`).
4. "Reset to Starter" prompts for explicit confirmation before overwriting current editor content, and preserves prior submitted snapshots in Attempt History.
5. Conflict handling: If a student opens the same challenge in two tabs and an older tab tries to overwrite a newer server draft (`draft_version` / `updated_at` check), UI warns and lets the student keep server copy or overwrite explicitly.

---

### 2.6 Compile, Run (Custom/Sample Input), & Submit (Official Evaluation)

**User Stories:**
- As a student, I want a fast **"Run"** button to compile and test my program on the sample input or my own custom stdin before I make an official submission.
- As a student, I want a clear **"Submit"** button to grade my code against all official test cases and save my attempt marks.

**Acceptance Criteria:**
1. **Run action (`POST /api/challenges/{id}/run`):**
   - Compiles with the exact LabCheck GCC C11 profile (`-std=c11 -Wall -Wextra -pedantic -O0 -g -fstack-protector-strong ... -lm`, `5,000 ms` timeout).
   - Executes once inside the isolated sandbox with user-selected `sample` stdin or `custom stdin` (bounded to `64 KiB`), enforcing the challenge's `ResourceLimits` (`timeout_ms`, `memory_limit_mb`, `output_limit_bytes`, `max_open_fds`).
   - Returns compile status, GCC diagnostics, execution status (`EXITED`, `RUNTIME_ERROR`, `TIME_LIMIT_EXCEEDED`, `OUTPUT_LIMIT_EXCEEDED`), exit code/signal, elapsed ms, bounded stdout, bounded stderr, and for `EXP12-Q01` a bounded preview of generated `encrypted.txt` (if created as a regular file).
   - **Does NOT record an official graded attempt** in progress/marks history.
2. **Submit action (`POST /api/challenges/{id}/submit`):**
   - Saves a durable immutable source snapshot for this attempt, compiles once, runs all bundled hidden test cases inside the isolated sandbox, evaluates via the trusted C core comparators (`exact`, `norm_ws`, `float_tol`, and declared files), computes marks (`max_marks * passed_tests / total_tests`), and records the attempt (unless `ATTEMPT_INFRA_ERROR`, which surfaces an honest retry error without penalizing/corrupting attempt count!).
3. Double-submission guard: In-flight `Run`/`Submit` disables repeat clicks and enforces per-user concurrency/rate limits (e.g., max 1 active job per user, bounded queue with clear "Queued (position N) / Compiling / Running..." feedback).
4. If the admin execution kill-switch is active (`execution_enabled = false`), `Run` and `Submit` return a clear `503` maintenance banner while still allowing reading and code editing/saving.

---

### 2.7 Evaluation Feedback & Attempt History

**User Stories:**
- As a student, when my code fails to compile or fails a test case, I want plain-English hints alongside the raw GCC or test diagnostics, and I want to view or restore my past submitted code.

**Acceptance Criteria:**
1. **Compile Error / Warnings View:**
   - Displays raw bounded GCC diagnostics cleanly (line/column numbers clickable/jumpable in the editor!) plus a **friendly beginner helper** mapping common GCC errors (e.g., missing `;`, undeclared identifier, missing `&` in `scanf`, `void main` `-Wmain` warning, implicit function declaration) to short C11 explanations—without altering or hiding the raw GCC message.
2. **Submission Results View:**
   - Shows overall verdict badge (`ACCEPTED`, `PARTIAL`, `FAILED`, `COMPILE_ERROR`), `passed / total` test meter, `earned / max` marks, and per-test cards (`Test 1..N`: `PASS`, `WRONG_ANSWER`, `RUNTIME_ERROR`, `TIME_LIMIT_EXCEEDED`, `OUTPUT_LIMIT_EXCEEDED`, `FILE_OUTPUT_MISMATCH`) with execution time (ms) and safe failure summaries (e.g., `Line 3 mismatch`, `Terminated by signal 11 (SIGSEGV)`, `Time limit exceeded (1000 ms)`).
   - **Hidden test protection:** Never print hidden test `tests/*.in`, expected `tests/*.out`, or expected `tests/*.files` verbatim in error cards. For Test 1 when it matches Sample 1 (or via explicit `Run Sample`), students can compare against the public sample.
3. **Attempt History Drawer/Tab:**
   - Lists every submitted attempt (`#1, #2, ...`, UTC/local formatted timestamp, status, `passed/total`, `marks`), with "View Code" and "Load into Editor" actions backed by the immutable snapshot saved at submission time.

---

### 2.8 Session Recovery & Sign-Out

**User Stories:**
- As a student on unstable Wi-Fi or switching computers, I want my code and progress preserved across browser refreshes, server restarts, and sign-outs.
- As a student on a shared college lab PC, I want Sign Out to completely revoke my session so the next student cannot access my account.

**Acceptance Criteria:**
1. Refreshing the browser during editing restores the saved draft immediately (combining server draft + newer local recovery prompt if needed).
2. If a `Run`/`Submit` HTTP request disconnects mid-flight, the client can fetch the completed attempt/job status cleanly on reload via `GET /api/jobs/{job_id}` or `GET /api/challenges/{id}/attempts`.
3. Clicking **Sign Out** (`POST /api/auth/logout`) revokes the server session token in the DB, clears the auth cookie, clears sensitive user state from browser `localStorage` if on a shared machine (or namespaces `localStorage` strictly by `user_id` and offers "Clear local drafts on sign-out"), and redirects to sign-in.
4. Navigating back or calling any `/api/*` endpoint after sign-out returns `401 Unauthorized`.

---

### 2.9 Admin / Instructor Controls

**User Stories:**
- As an instructor/admin, I want to invite students, disable or revoke compromised accounts, monitor VM health and execution queue depth, inspect student progress, and disable code execution immediately if abuse occurs.

**Acceptance Criteria:**
1. Every `/api/admin/*` route enforces server-side `user.role == "admin"` check (never trusting client flags); initial admin account is provisioned securely via CLI bootstrap script on the VM (`python -m app.cli create-admin`), never hardcoded default credentials.
2. **Access Management:** Create single-use or batch invite codes with expiration; list users; disable/re-enable accounts; revoke all active sessions for a user; reset user password via one-time reset token.
3. **Execution & System Health:** Live status view showing active/queued sandbox jobs, worker availability, disk/RAM/CPU usage summary, recent execution error/timeout spikes, and an immediate **Execution Kill-Switch** toggle (`POST /api/admin/execution/toggle`) persisted in DB so restarts preserve disabled state.
4. **Academic Progress & Support View:** View per-challenge completion matrix across students, inspect a specific student's submission attempts/diagnostics for debugging/help, and export CSV/JSON progress reports (excluding password hashes/session tokens).
5. **Audit Log:** Immutable DB table logging sensitive admin and security actions (login failures threshold, invite creation, user disable/revoke, kill-switch toggle, viewing another student's source) with actor ID, timestamp, target, and summary.

---

### 2.10 Security, Retention, and Support

**User Stories:**
- As the platform operator, I need strict abuse limits, hostile-code sandboxing, clear data retention/backup procedures, and a self-service Help page so students can troubleshoot issues themselves.

**Acceptance Criteria:**
1. **Input & Resource Caps:**
   - Source code max size: `65,536` bytes (`64 KiB`); custom stdin max size: `65,536` bytes; request body max size enforced at both Nginx (`client_max_body_size 256k`) and FastAPI.
   - Execution rate limits per user (e.g., max `10` runs/submits per minute, max `1` concurrent execution per user, global queue depth cap).
2. **Hostile-Code Sandbox Verification (M13 Gate):**
   - Verified in the actual Hyper-V VM against: infinite loop, `while(1) malloc(...)`, `fork()` bomb, filesystem escape (`/etc/passwd`, `/var/run/docker.sock`, `/opt/labcheck-portal`), network egress/port scan (`socket`/`connect`), signal `kill(-1, SIGKILL)`, disk/output flood, and `reference.c`/`tests/*.out` access attempts.
3. **Retention & Backups:**
   - Ephemeral sandbox containers and temp work directories are destroyed immediately after each job (`--rm` + verified cleanup check).
   - Durable database (`SQLite WAL` via `.backup` online snapshot API) backed up on a documented schedule with tested restore procedure; configurable retention policy for old draft/run logs vs. official graded submissions.
4. **Student Help Page (`/help`):**
   - Explains GCC C11 requirements (`int main(void)` vs `void main()`, why extra `printf("Enter n: ")` prompts cause `WRONG_ANSWER`, how `norm_ws` / `float_tol` / `EXP12` `encrypted.txt` work, and how practice marks `0–10` differ from college internal assessment).

---

## 3. Core Domain Model (Target Schema Summary)

- `users`: `id`, `username`/`email`, `roll_no` (nullable), `display_name`, `role` (`student` | `admin`), `password_hash`, `is_active`, `created_at`, `last_login_at`
- `invites`: `id`, `code_hash` (or token hash), `role`, `created_by`, `max_uses`, `used_count`, `expires_at`, `revoked_at`, `note`
- `sessions`: `id`, `user_id`, `token_hash`, `created_at`, `expires_at`, `revoked_at`, `user_agent_hash`
- `drafts`: `(user_id, challenge_id)` PK, `source_code`, `version`, `updated_at`
- `attempts`: `id`, `user_id`, `challenge_id`, `attempt_no`, `source_code` (immutable snapshot), `status` (`COMPILE_ERROR` | `ACCEPTED` | `PARTIAL` | `FAILED`), `passed_tests`, `total_tests`, `earned_marks`, `max_marks`, `compile_diagnostics`, `created_at`
- `attempt_test_results`: `attempt_id`, `test_index`, `status`, `elapsed_ms`, `exit_code`, `term_signal`, `safe_detail`
- `system_settings`: `key`, `value` (e.g., `execution_enabled`)
- `audit_logs`: `id`, `actor_user_id`, `action`, `target_type`, `target_id`, `metadata_json`, `created_at`

---

## 4. Recommended Vertical Slice Plan (After ADR Review)

1. **Slice 1 — Headless C Core Adapter + Local Auth/DB Vertical Slice (`EXP01-Q01` & `EXP04-Q02`):**
   - Build `build/labcheck_eval_worker` (`CORE_OBJS` + JSON CLI) + C unit tests for JSON output and two-stage evaluation parity (`21/21` bundles).
   - Build FastAPI app structure inside repository (`portal/`) with SQLite migrations, invite auth, dashboard, `EXP04-Q02` workspace, autosave, Run/Submit, and Playwright/pytest E2E tests (initially using local worker behind strict limits in dev test mode while M13 sandbox runs in parallel).
2. **Slice 2 — M13 Sandbox & Privileged Broker (`labcheck-execd`):**
   - Test `gVisor/runsc` + hardened Docker in Hyper-V VM; implement narrow Unix-socket broker; run hostile-code test suite; retire `/usr/local/sbin/labcheck-sessionctl` and sudoers rule.
3. **Slice 3 — Generalize All 21 Challenges + Attempt History + `EXP12-Q01` Artifact Preview:**
   - Verify all 12 experiments, 21 challenges, 112 tests through the web API & UI (`reference.c` sanity pass in isolated test script without exposing solutions).
4. **Slice 4 — Admin Console, Observability, Capacity Load Test, & Deployment Hardening (M14–M15):**
   - Admin pages, kill-switch, backup/restore test, concurrency benchmark on VM, TLS/Cloudflare Tunnel readiness gates.

---

## 5. Open Decisions Requiring Owner Input (Section 5.4)

1. **Canonical Inventory File (`LabCheck_Official_Challenge_Inventory_v0.1.md`):** Not present in repo or VM; confirm whether an external copy exists to restore into `docs/` (no `data/challenges/` changes will be made without it).
2. **Student Identity Fields & Onboarding Flow:** Should invite/registration collect `college roll number + email + full name` (specific to XIE FE), or keep `email/username + display name` generic with optional `student_id`/`cohort` fields so it isn't hard-coded to one college/batch? *(Recommendation: generic `username`/`email` + `display_name` + optional `cohort` & `roll_number` metadata.)*
3. **Single Cohort vs. Multi-Cohort / Instructor Scoping:** Will one cohort use this initially, or should courses/cohorts be modeled cleanly now? *(Recommendation: simple `cohort` string/table on `users` & `invites` costs very little now and avoids hard-coding one class.)*
4. **Domain, Cloudflare Tunnel, & Hosting Budget:** Confirm whether a custom domain is already owned or if there is any budget limit before M15 ingress setup.
5. **VM Privileged Access Workflow:** Currently `/opt/labcheck-portal`, `/var/run/docker.sock`, `/usr/local/sbin/labcheck-sessionctl`, and `/etc/sudoers.d/labcheck-web-sessionctl` are inaccessible to `labadmin` without interactive `sudo`. Confirm how the owner prefers privileged inspection, `runsc` testing, and `/opt/labcheck-portal` deployment to be coordinated.
