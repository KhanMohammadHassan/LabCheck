# ADR-001: Student-Facing Product Architecture — Browser-Native Workspace vs. Terminal (`ttyd` + Vim)

**Status:** Proposed — Pending Technical LLM & Owner Review (per Handoff Section `4.9` & Action `3`)  
**Date:** 2026-12-12  
**Author:** Antigravity  
**Context:** LabCheck (`FE1VSEC1` C Programming Lab Platform)  
**Target VM Capacity:** `6` vCPUs, `7.2 GiB` RAM (+ `4 GiB` swap), `28 GiB` `/` (`18 GiB` free, `60 GiB` disk)

---

## 1. Decision Context

LabCheck already has a verified, zero-warning C11 core and `ncurses` + Vim terminal application (`53/53` unit tests, `21/21` challenge bundles, `112/112` test cases). An early proof of concept containerized `./build/labcheck` and exposed it via `ttyd` behind Nginx, alongside a skeleton FastAPI portal (`/opt/labcheck-portal`).

The owner has explicitly shifted the goal from "quickest public terminal beta" to the **complete LabCheck deliverable**: an accessible, reliable, secure web platform for **first-year engineering students** who may have zero Linux, shell, or Vim experience.

Before committing major implementation effort (M11–M15), we must decide between two primary student UX and execution architectures:

- **Option A:** Browser portal + containerized `ncurses` + Vim UI over `ttyd` WebSockets.
- **Option B:** Browser-native learning workspace (web UI + in-browser editor + structured feedback) reusing the existing C11 evaluation core (`challenge.c`, `compiler.c`, `process_runner.c`, `evaluator.c`) inside an ephemeral isolated execution plane, while keeping `./build/labcheck` as a regression-tested local CLI.

---

## 2. Options Analysis

### Option A: Browser Portal + `ttyd` + Containerized `ncurses` / Vim

In Option A, the portal authenticates students, spawns per-student systemd units (`labcheck-session@.service`) running `ttyd` + Docker containers (`labcheck:local`), dynamically updates Nginx snippets, and embeds or proxies a full-screen WebSocket terminal running `./build/labcheck` and `/usr/bin/vim`.

**Strengths:**
- Maximum reuse of existing presentation code (`src/ui.c`, `src/editor.c`, `src/app.c`) with minimal UI rewriting.
- Uses existing `Dockerfile` and `ttyd` session template proof-of-concept.

**Critical Weaknesses:**
- **Poor usability for first-year students:** Students must understand modal Vim (`i`, `Esc`, `:wq`, `:q!`), terminal clipboard quirks (browser copy/paste inside `xterm.js`/`ttyd` + Vim), and `80x24` terminal minimum guards (`ui.c` locks out narrow windows/tablets).
- **Poor persistence & recovery:** Current container mounts `/opt/labcheck/user_data` as ephemeral `tmpfs`. Mounting persistent per-student host directories into interactive Vim containers introduces root/UID-mapping complexity, file locking/corruption risks across reconnects, and `.swp` stale-file UX bugs. Even if synced back to a database, `storage.c` overwrites `<ID>.c` in place and does not snapshot attempt code or compiler diagnostics.
- **High idle resource waste:** Each active student holds an interactive `ttyd` process + container + `ncurses` + `vim` process alive for the entire study session (up to `768 MiB` memory cap reserved per active student), severely limiting concurrency on a `7.2 GiB` VM (`~6–8` idle students could exhaust comfortable RAM headroom, even when nobody is compiling).
- **Complex & fragile lifecycle / security surface:** Requires dynamic per-session TCP port allocation (`PORT`), dynamic Nginx include reloads (`nginx -s reload`), WebSocket auth checks at Nginx (`auth_request` or signed tokens), and session-reaping choreography when WebSockets drop (`ttyd -o` kills the session on a single tab refresh or flaky Wi-Fi blip!).
- **Hard to deliver modern product features:** Inline sample comparisons, autosave, attempt history diffs, student-friendly compiler hints, instructor progress dashboards, and mobile/accessibility compliance are awkward or impossible inside an `80x24` ASCII `ncurses` frame.

---

### Option B: Browser-Native Workspace + Reused C Evaluation Core (`CORE_OBJS`) + Ephemeral Sandbox

In Option B, students interact with a clean, responsive FastAPI-backed web application (dashboard, experiment list, split-pane problem/contract view, in-browser code editor with starter templates and autosave, "Run Sample / Custom Input", "Submit for Grading", structured compiler hints, per-test verdict cards, and attempt history).

Crucially, **we do NOT rewrite the C grading logic in Python**. Instead:
1. A thin, non-`ncurses` C worker binary (`build/labcheck_eval_worker`, linked strictly against `CORE_OBJS`: `challenge.o`, `compiler.o`, `process_runner.o`, `evaluator.o` + `-lm`) exposes two deterministic subcommands outputting bounded JSON:
   - `run`: compiles a student `.c` file via `compiler_compile()` and executes it once via `process_runner_run()` against a supplied stdin file (for sample/custom-stdin interactive testing).
   - `evaluate`: executes `evaluator_evaluate_submission()` against a challenge bundle (`data/challenges/experiment_NN/QNN`), returning exact status, marks, compiler diagnostics, and per-test verdicts (while never exposing hidden test expected stdout/files to the student!).
2. **Every compile/run/evaluate request runs inside an ephemeral, single-job sandbox** (short-lived isolated container/runtime such as `gVisor/runsc` after VM compatibility verification, invoked via a narrow root-owned Unix-socket execution broker—never via sudoers wildcards or `docker.sock` inside `labcheck-portal`).
3. **Persistence lives cleanly in the control plane** (SQLite with WAL mode + tested backups, or PostgreSQL if multi-worker scaling is ever needed): user accounts, invites, autosaved code drafts, immutable source snapshots per attempt, compiler diagnostics, per-test results, and audit logs.
4. The existing `./build/labcheck` CLI remains untouched and regression-tested (`53/53` unit tests, `21/21` bundles) as a local fallback and academic reference artifact.

**Strengths:**
- **Zero Linux/Vim barrier for first-year students:** Familiar browser editor (line numbers, syntax highlighting, bracket matching, starter template, keyboard/mouse accessible, normal copy-paste, autosave).
- **100% grading parity:** Reuses the exact C11 compiler profile, resource limits, process-group reaper, `exact`/`norm_ws`/`float_tol` comparators, and `EXP12-Q01` `encrypted.txt` file verification (`CORE_OBJS`).
- **Massive concurrency & memory efficiency:** Students reading instructions or typing code consume **zero** sandbox containers and **zero** compiler RAM! Only active compile/run/submit bursts (~0.2–2 seconds each) enter a bounded execution queue (e.g., max `3–4` concurrent sandboxes on `6` vCPUs), letting `50+` students browse and edit simultaneously on `7.2 GiB` RAM.
- **Clean refresh/disconnect recovery:** Drafts autosave continuously to browser `localStorage` + server DB; refreshing a tab or switching laptops never loses code or kills a running container session.
- **Clean security boundary:** `labcheck-web` never mounts `docker.sock`, never spawns interactive shells, never holds dynamic Nginx config permissions, and never gives students an interactive shell inside a container. Challenge `reference.c` and hidden `tests/*.out` never need to be mounted into student-writable workspaces (`tests/` can be mounted read-only strictly inside the evaluation worker stage, or evaluated after the untrusted student binary finishes!). *(See Security Note in Section 4!)*

**Weaknesses:**
- Requires building the web UI, authentication, database schema, C-to-JSON worker binary, and narrow execution broker from scratch rather than reusing `ui.c`/`editor.c`.
- Upfront engineering work is higher than wrapping `ttyd`, though much lower long-term operational and debugging pain.

---

## 3. Scored Comparison Matrix (1 = Poor, 5 = Excellent)

| Criterion | Weight | Option A (`ttyd` + `ncurses`/Vim) | Option B (Browser-Native + C Core) | Notes |
|---|---:|---:|---:|---|
| **1. Student Usability** | 20% | **1.5 / 5** | **5.0 / 5** | Option A forces modal Vim (`:wq`), terminal paste quirks, and `80x24` constraints on beginners; Option B gives instant web editor, starter code, clear diagnostics, and accessible controls. |
| **2. Code Reuse** | 10% | **4.5 / 5** | **3.5 / 5** | Option A reuses `ui.c`/`editor.c`/`app.c` too; Option B reuses the entire grading core (`challenge.c`, `compiler.c`, `process_runner.c`, `evaluator.c`) and all `21` bundles with 100% behavioral parity, replacing only the UI/storage layer. |
| **3. Time to Complete Product** | 10% | **3.0 / 5** | **3.5 / 5** | Option A is faster for a *terminal demo*, but wiring WebSocket auth, dynamic Nginx/port allocation, persistent `user_data` sync, Vim crash recovery, and instructor dashboards makes Option A *slower* for the **complete** product. |
| **4. Reliability & Recovery** | 15% | **1.5 / 5** | **4.5 / 5** | `ttyd -o` kills containers on refresh/network hiccup; Option B keeps editing stateless/autosaved in DB and runs short stateless jobs. |
| **5. Security & Isolation** | 20% | **2.5 / 5** | **4.5 / 5** | Option A gives students interactive persistent shell/Vim sessions in long-lived containers with mounted writable `user_data` and WebSocket proxying. Option B removes interactive shells, separates control plane from ephemeral single-job sandboxes, and isolates hidden test data. |
| **6. Persistence & Integrity** | 10% | **2.0 / 5** | **5.0 / 5** | `attempts.tsv` + single overwritten `.c` file on `tmpfs` vs. ACID DB schema with per-user ownership, autosave drafts, immutable attempt snapshots, and audit logs. |
| **7. Deployment & Capacity** | 10% | **2.0 / 5** | **4.5 / 5** | Option A needs dynamic ports, dynamic Nginx includes, and ~768 MB/active user (`~6–8` users max). Option B uses static Nginx -> FastAPI -> bounded queue of 3–4 short-lived sandboxes (`50+` concurrent students editing comfortably). |
| **8. Ongoing Maintenance** | 5% | **2.0 / 5** | **4.5 / 5** | Debugging ncurses/PTY/ttyd/Nginx reload races vs. standard HTTP/REST API + automated Playwright/pytest + C unit tests. |
| **Weighted Score** | **100%** | **2.28 / 5.00** | **4.55 / 5.00** | **Option B wins decisively (+2.27 points).** |

---

## 4. Recommendation & Target Architecture (Option B)

**Recommendation:** Adopt **Option B (Browser-Native Workspace reusing the C Evaluation Core)** as the primary LabCheck student product, while keeping `./build/labcheck` untouched/passing as the local reference CLI.

### Key Architectural Boundaries in Option B

1. **Web / Control Plane (`labcheck-portal`, FastAPI as `labcheck-web`):**
   - Binds strictly to `127.0.0.1:8000` behind Nginx (HTTPS/Cloudflare Tunnel later).
   - Serves server-rendered HTML/CSS/JS + lightweight vendored browser code editor (CodeMirror 6 or CodeMirror 5 bundled locally—zero external CDN dependency at runtime).
   - Owns authentication, invite tokens, RBAC (`student`, `admin`), CSRF protection, rate limiting, SQLite (WAL) database, and read-only challenge metadata (`problem.txt`, `samples/`, `meta.cfg` — **never** serving `reference.c` or `tests/` to student API responses).
   - Exposes REST/JSON endpoints (`/api/challenges`, `/api/drafts`, `/api/run`, `/api/submit`, `/api/attempts`, `/api/admin/*`).

2. **Headless C Evaluation Adapter (`src/eval_worker_main.c` -> `build/labcheck_eval_worker`):**
   - Links strictly with `CORE_OBJS` (`challenge.o`, `compiler.o`, `process_runner.o`, `evaluator.o` + `-lm`)—zero `<ncurses.h>`.
   - Provides strict JSON output over `stdout` for:
     - `--mode run` (compile student source + run once with supplied stdin + limits, returning stdout/stderr/exit status/elapsed ms/truncation flags).
     - `--mode evaluate` (run `evaluator_evaluate_submission()` for a challenge ID, returning `status`, `passed_tests`, `total_tests`, `earned_marks`, `max_marks`, `compile_diagnostics`, and per-test status/timing/sanitized detail).
   - Keeps 100% compatibility with existing `53/53` tests and `21/21` `verify_challenges`.

3. **Execution Isolation Plane (Critical Security Split — M13):**
   - **Important Security Upgrade over naive containerization:** Notice a subtle threat if the C evaluator (`labcheck_eval_worker`) runs *inside the same container filesystem* with `data/challenges/EXP*/tests/` mounted: malicious student code compiled and run inside that container could try to inspect `/proc` or race/read mounted `tests/*.out` or `reference.c` if both run under the same UID!
   - **Two-stage execution pattern (recommended for Technical LLM audit):**
     - **Stage 1 (Untrusted Execution inside Sandbox):** The sandbox (`gVisor/runsc` + Docker `--network none --read-only --cap-drop=ALL --security-opt=no-new-privileges --pids-limit=64 --memory=...`) receives ONLY the student's `solution.c` and the test input (`tests/NN.in` or custom `stdin`), **NOT** `tests/*.out`, **NOT** `reference.c`, and **NOT** other students' files! Inside the sandbox, GCC compiles `solution.c` and runs the student binary under `process_runner` limits, writing captured `stdout`, `stderr`, exit/signal metadata, and any declared output artifact (e.g., `encrypted.txt` for `EXP12-Q01`) to a bounded job output directory.
     - **Stage 2 (Trusted Grading in Control/Worker Plane):** Back outside the untrusted sandbox (running on trusted inputs—pure byte comparison, never executing student code), `evaluator_compare_outputs()` and declared-artifact `memcmp()` compare the captured outputs against `data/challenges/.../tests/NN.out` and `tests/NN.files`!
     - *Alternative:* Even if `labcheck_eval_worker` runs inside a two-UID container where `tests/` is `0700 evaluator:evaluator` and student binary drops privileges to `student` (`10001`), splitting untrusted compile/execute from trusted test-oracle comparison **completely eliminates** any possibility of a student C program reading `reference.c` or hidden `tests/*.out` expected answers!
   - **Narrow Privilege Broker (`labcheck-execd`):** Runs as root (or dedicated Docker-scoped broker) listening on a `0660 root:labcheck-web` Unix domain socket. Accepts only a strictly validated JSON/struct job request (`job_id`, `source_bytes` <= 64 KiB, `mode`, `challenge_id` allowlist, optional `custom_stdin` <= 64 KiB). No arbitrary host paths, no container names from client, no shell strings, no arbitrary systemctl calls.

---

## 5. Explicit Assumptions (For Technical LLM & Owner Review)

1. **Academic Scope:** All `12` experiments (`21` challenges, `112` tests) remain single-file C11 programs using standard library + `-lm` + `stdin`/`stdout` (plus `encrypted.txt` in `EXP12-Q01`), with no interactive GUI or networking needed in student programs.
2. **Custom Interactive Input:** First-year students occasionally test edge inputs before submitting; supporting an explicit `Run` button (with sample input pre-loaded or custom stdin textarea) satisfies interactive debugging without requiring a live PTY/terminal.
3. **Optional Local CLI:** Students who *want* the original `ncurses`/Vim experience on their own Linux/WSL machine can still clone the repo and run `./build/labcheck`; we do not need to maintain `ttyd` in production unless explicitly requested as an advanced toggle.
4. **VM Single-Node Deployment:** LabCheck runs on a single Hyper-V Ubuntu VM (`6` vCPUs, `7.2 GiB` RAM). Bounded execution concurrency (`MAX_CONCURRENT_JOBS=3` or `4`) + SQLite WAL is sufficient for single-cohort college practical usage (`~30–80` students), avoiding unnecessary Kubernetes/Redis/Postgres operational overhead while keeping DB access cleanly abstracted behind a repository layer.
5. **Runtime Compatibility Verification Required (M13):** `gVisor/runsc` is **not yet installed** on `labcheck-server` and runs nested inside Hyper-V Ubuntu (`Linux 7.0.0-48-generic`). Compatibility (`ptrace` vs `systrap` platform in Hyper-V nested environment) and GCC compilation speed under `runsc` must be benchmarked in M13 before committing to `runsc` vs alternatives (e.g., Firecracker/Kata or hardened container + seccomp + AppArmor + rootless/userns).
6. **Node.js Absence:** `node` and `npm` are not installed on the VM. Frontend code can be built without Node (clean modular ES6 + vendored pre-built CodeMirror bundle) or Node can be installed only if a build pipeline is justified.

---

## 6. Technical LLM Review Checklist (Section 4.9 Gate)

Before starting M11/M12/M13 implementation, the Technical LLM should independently audit:
1. **Two-stage Sandbox vs. Single-container Parity:** Verify that separating untrusted compile+execute (`Stage 1` inside sandbox, receiving only `solution.c` + `.in` inputs) from trusted `evaluator_compare_outputs` (`Stage 2` in C worker/library) preserves 100% fidelity on `RLIMIT_FSIZE`/`SIGXFSZ`, `EXP12-Q01` `encrypted.txt` capture, and `exact`/`norm_ws`/`float_tol` rules—while guaranteeing student code can never read `reference.c` or hidden `tests/*.out`.
2. **Hyper-V Nested Sandbox Feasibility:** Evaluate `gVisor/runsc` (`--platform=systrap` vs `kvm`/`ptrace`) inside Hyper-V Ubuntu `26.04` (`Linux 7.0.0-48-generic`) and fallback options if Hyper-V disables nested virtualization (`kvm`) or `systrap` performance impacts GCC latency.
3. **Compile-Once vs. Per-Test Container Strategy:** Inside a single ephemeral `Stage 1` container per submission (`~1–2s` total), compiling once and executing the `1..12` test inputs sequentially as an unprivileged UID inside the sandbox avoids `12x` container startup overhead (~`12 * 300ms`). Verify process isolation between sequential test runs within the same student submission (fresh `work/` dir per test, `kill(-pgid, SIGKILL)` + container destroyed immediately after submission).
4. **Control-Plane DB & Secret Model:** Confirm SQLite WAL + `labcheck-execd` Unix socket broker avoids all `sudoers` rules (`labcheck-web-sessionctl` can be retired completely!).
5. **Frontend Editor Supply-Chain:** Confirm bundling pre-built static CodeMirror assets locally (with SHA-256 verification) vs. installing Node/npm on the production VM.
