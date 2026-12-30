# LabCheck

[![LabCheck C11 CI](https://github.com/KhanMohammadHassan/LabCheck/actions/workflows/ci.yml/badge.svg)](https://github.com/KhanMohammadHassan/LabCheck/actions/workflows/ci.yml)

**A local C programming practice and automated evaluation system for `FE1VSEC1`, built with C11, GCC, POSIX.1-2008, Vim, and ncurses.**

LabCheck lets First-Year Engineering students practice all **12 official practical experiments (21 numbered questions)** from the **Xavier Institute of Engineering (XIE)** *C Programming for Problem Solving (`FE1VSEC1`)* curriculum directly inside a Linux terminal—pairing problem statements and deterministic I/O contracts with live Vim editing, strict C11 GCC compilation, isolated test execution, and local progress persistence.

---

## 🌐 Live Web Pilot — Real Students, Real Usage

**Try it live: https://labcheck-server.tail49f31e.ts.net** — create a free account (open registration) and practise in your browser: read the problem, write C code with autosave, Run it, and Submit for auto-grading in an isolated sandbox — the same 21 challenges / 112 tests as the CLI below.

![LabCheck Instructor/Admin Console showing real registered users](docs/reports/2026-12-30_admin_dashboard_users.png)

| Proof of work (production snapshot, 2026-12-30) | |
|---|---|
| External students registered via the public URL (Dec 13–15, 2026) | **10 students** |
| Students who saved coding drafts | 7 of 10 (8 drafts) |
| Graded submissions by real students | 6 |
| Challenges available in browser | 21 (112 grading tests) |
| Hosting cost | **$0** (self-hosted VM + free tunnel) |
| Public pilot live since | 2026-12-13 |

Full accounting (including how test/internal accounts were excluded):
[`docs/reports/2026-12-30_real_users_proof_of_work.md`](docs/reports/2026-12-30_real_users_proof_of_work.md)

- **Browser-native workspace** — no Linux/terminal setup needed for students; editor, autosave, Run/Submit all in the page
- **Sandboxed grading** — submissions compile and run in ephemeral gVisor containers via a narrow broker; the host and other students stay isolated
- **Open registration** since 2026-12-30 — anyone can create an account and start practising (per-user rate limits + admin kill-switch included)

---

## Key Features

- **All 12 Syllabus Practicals (21 Challenges, 112 Tests):** Covers Experiments `1` through `12` (`EXP01-Q01` to `EXP12-Q01`) in numeric order with `21` sample cases and `112` bundled evaluation tests.
- **Original Question vs. LabCheck Contract Separation:** Every problem detail screen separates the verbatim **Official Question** from the automated **LabCheck I/O Contract** and **Source & Provenance Note**.
- **Cinematic Dark RPG Terminal UI (`ncurses`):** Starts with a 14-frame deterministic ASCII architectural gate reveal (`45 ms`/frame, skippable with any keypress) and renders an `80x24`-minimum RPG HUD with live `SOLVED`, `PASS`, and `SCORE` meters plus responsive resize handling.
- **Integrated Foreground Vim Workflow:** Cleanly suspends `ncurses` (`def_prog_mode()` + `endwin()`), launches `/usr/bin/vim -- <abs_path>` in the controlling TTY foreground group, restores state via `TIOCGWINSZ` + `resizeterm()`, and checks for non-empty saved files before compiling.
- **Automated C11 Compilation & Resource-Limited Execution:** Invokes `gcc` directly (`execvp`) without `/bin/sh` (`5,000 ms` timeout) and runs each test case inside an isolated temporary `work/` directory (`1,000 ms` default wall limit, parent-owned `capture/` outside `work/`).
- **Three Deterministic Output Comparators + File Verification:** Supports `exact` (`14` bundles), `norm_ws` (`4` bundles), and guarded `float_tol` (`3` bundles), plus byte-for-byte generated-file comparison (`encrypted.txt` in `EXP12-Q01`).
- **Append-Only Local Persistence:** Logs completed attempts with UTC ISO-8601 timestamps in `user_data/attempts.tsv`, aggregating best marks (`0–10` internal practice marks per question) and latest verdict while skipping infrastructure errors.
- **Headless Challenge Verifier (`./build/verify_challenges`):** Standalone non-`ncurses` binary validating all 21 official `reference.c` programs (`21/21` accepted, `112/112` tests).

---

## Technology Stack

| Layer | Technology |
|---|---|
| Core Application | ISO C11 (`-std=c11 -Wall -Wextra -Wpedantic -Werror=implicit-function-declaration -O2`) |
| System Interfaces | POSIX.1-2008 (`-D_POSIX_C_SOURCE=200809L`: `fork`, `execv`/`execvp`, `setpgid`, `kill`, `dup2`, `setrlimit`, `clock_gettime`, `lstat`, `O_NOFOLLOW`) |
| Terminal UI | Core `ncurses` (`src/ui.c` exclusively) |
| Integrated Editor | `/usr/bin/vim` |
| Student Submission Toolchain | GNU `gcc` (`-std=c11 -Wall -Wextra -pedantic -O0 -g -fstack-protector-strong ... -lm`) |
| Build & Verification | GNU `make`, 9 modular C unit test suites (`53/53` tests), GitHub Actions (`ubuntu-latest`) |

---

## Architecture Overview

LabCheck cleanly separates its `ncurses` interface from backend compilation, execution, grading, and persistence:

```text
  Interactive Entry (./build/labcheck)               Headless Verifier (./build/verify_challenges)
  ====================================               =============================================

          src/main.c                                           src/verify_main.c
              │                                                        │
              ▼                                                        │
          src/app.c (Workflow State Machine)                           │
         ┌────┴───────────────────────────────────┐                    │
         ▼                                        ▼                    ▼
   Interactive Layer                    Headless Evaluation Core (zero <ncurses.h>)
  ┌─────────────────────┐              ┌────────────────────────────────────────────┐
  │ src/ui.c (ncurses)  │              │ src/challenge.c   (bundle & meta loader)   │
  │ src/editor.c (Vim)  │              │ src/evaluator.c   (comparators & scoring)  │
  │ src/storage.c (TSV) │              │   ├── src/compiler.c        (GCC runner)   │
  └─────────────────────┘              │   └── src/process_runner.c  (test child)   │
                                       └────────────────────────────────────────────┘
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for a plain-language guide to every C source module and header contract.

---

## Installation Prerequisites

- **OS:** Linux with an interactive POSIX terminal (`>= 80x24`, non-root user)
- **Packages:** `gcc`, `make`, `libncurses-dev` (headers + runtime shared library), and `vim` in `PATH`

On Ubuntu / Debian:

```bash
sudo apt-get update
sudo apt-get install -y gcc make libncurses-dev vim
```

---

## Build, Run, Test & Challenge Verification

All commands below use targets defined in [`Makefile`](Makefile):

### Build & Run

```bash
make clean
make headers-check
make all
./build/labcheck
```

*(LabCheck intentionally refuses startup as `root` / `sudo` and prints CLI usage with `./build/labcheck --help`.)*

### Unit Tests (`53/53` across 9 Suites)

```bash
make test
```

Individual suite targets: `make test-challenge` (`8/8`), `make test-compiler` (`9/9`), `make test-runner` (`7/7`), `make test-evaluator` (`8/8`), `make test-storage` (`5/5`), `make test-editor` (`5/5`), `make test-verifier` (`4/4`), `make test-app` (`4/4`), and `make test-main` (`3/3`). Optional manual real-TTY editor check: `make test-editor-manual`.

### Challenge Reference Verification (`21/21` Bundles, `112/112` Tests)

```bash
make verify-challenges
./build/verify_challenges
```

Expected final summary:

```text
Overall: 21 bundles, 21 accepted, 0 failed — PASS
```

---

## Keyboard Controls

| Screen | Key(s) | Action |
|---|---|---|
| **Startup Intro** | Any non-resize key | Skip intro animation and enter Challenge List |
| **Challenge List** | `Up`/`k`, `Down`/`j`, `PgUp`/`PgDn`, `Home`/`End` | Navigate challenges |
| | `Enter` | Open selected challenge details |
| | `q` / `Q` | Quit LabCheck |
| **Challenge Detail** | `Up`/`k`, `Down`/`j`, `PgUp`/`PgDn`, `Home`/`End` | Scroll statement, I/O contract, provenance, samples |
| | `e` / `E` | Suspend UI and open persistent `.c` file in **Vim** |
| | `r` / `R` | Compile `.c` submission and run all bundled tests |
| | `b` / `B` | Back to Challenge List |
| | `q` / `Q` | Quit LabCheck |
| **Inside Vim** | `i` | Insert/edit C code |
| | `Esc` then `:wq` + `Enter` | Save changes and return to LabCheck |
| | `Esc` then `:q!` + `Enter` | Exit Vim without saving |
| **Attempt Result** | `Up`/`k`, `Down`/`j`, `PgUp`/`PgDn`, `Home`/`End` | Scroll compiler diagnostics or per-test results |
| | `b` / `B` | Return to Challenge Detail |
| | `l` / `L` | Return to Challenge List |
| | `q` / `Q` | Quit LabCheck |
| **Notice Modal** | `Enter`, `Space`, `b`/`B`, `q`/`Q` | Acknowledge and continue |
| **Resize Guard (`< 80x24`)** | Enlarge window / `q` | Automatically resumes once `>= 80x24`, or quits cleanly |

---

## Screenshots

All screenshots below were captured from live X11 `xterm` sessions running `./build/labcheck` and `/usr/bin/vim`:

| Startup ASCII Gate (`80x24`) | Challenge List HUD (`80x24`) |
|---|---|
| ![Startup Intro](docs/m7_screenshots/01_startup.png) | ![Challenge List](docs/m7_screenshots/02_challenge_list.png) |

| Challenge Details (`EXP04-Q02`) | Live Vim Editing (`EXP04-Q02.c`) |
|---|---|
| ![Challenge Detail](docs/m7_screenshots/03_challenge_details.png) | ![Vim Editor](docs/m7_screenshots/04_vim_editor.png) |

| Accepted Result (`8/8 PASS`) | Compile Error Diagnostics (`EXP01-Q01`) |
|---|---|
| ![Accepted Result](docs/m7_screenshots/05_accepted_result.png) | ![Compile Error](docs/m7_screenshots/06_compile_error.png) |

| Failed / Wrong Answer (`EXP04-Q01`) | Persisted Progress List |
|---|---|
| ![Wrong Answer](docs/m7_screenshots/10_wrong_answer.png) | ![Saved Progress](docs/m7_screenshots/07_saved_progress.png) |

| File Artifact Check (`EXP12-Q01 encrypted.txt`) | Undersized Guard (`70x20`) |
|---|---|
| ![Experiment 12 File Output](docs/m7_screenshots/11_exp12_file_output.png) | ![Resize Guard](docs/m7_screenshots/08_terminal_resize.png) |

**Responsive Wide Terminal View (`112x32`):**

![Responsive Wide Layout](docs/m7_screenshots/09_terminal_resize_wide.png)

---

## Execution-Safety Limitation

> **Important Security Notice:** LabCheck is a **local educational practice runner with defensive resource limits—NOT a secure sandbox for untrusted or hostile code.** During test execution, LabCheck closes inherited file descriptors (`>= 3`), executes inside an isolated temporary `work/` directory (`capture/` sits outside `work/`), enforces `setrlimit()` guardrails (`RLIMIT_AS = 256 MiB`, `RLIMIT_FSIZE = output_limit + 1`, `RLIMIT_NOFILE = 64`, `RLIMIT_CORE = 0`, `RLIMIT_CPU`), and terminates entire process groups on timeout (`kill(-pgid, SIGKILL)`, `1,000 ms` test / `5,000 ms` compile). Compiled binaries still execute directly under the logged-in non-root user's UID and can access files permitted to that user.

---

## Project Structure

```text
LabCheck/
├── .github/workflows/ci.yml      # Ubuntu CI: clean build, headers-check, 53/53 tests, 21/21 verify
├── .gitignore                    # Excludes /build/, /user_data/*, *.o, *.log, *.zip, .env*
├── Makefile                      # Strict C11 build, test suites, headers-check, verify-challenges
├── README.md
├── include/                      # 9 public C headers (app, challenge, common, compiler, editor, evaluator, process_runner, storage, ui)
├── src/                          # 10 C11 source modules (main, verify_main, app, ui, editor, challenge, compiler, process_runner, evaluator, storage)
├── data/challenges/              # 21 self-contained challenge bundles (experiment_01..12/QNN)
├── tests/                        # 9 unit test suites, UI/editor stubs, fixtures & sample programs
├── user_data/.gitkeep            # Local runtime workspace directory (submissions/ & logs stay untracked)
└── docs/
    ├── ARCHITECTURE.md           # Concise plain-language overview of every C module
    ├── M7_COMPLETION_REPORT.md   # Final M7 visual overhaul & verification report
    ├── m7_screenshots/           # Captured X11 PNG screenshots & PTY frame logs
    └── submission/               # Academic mini-project report (.md), code appendix, viva guide & checklist
```

---

## Academic Course Alignment (`FE1VSEC1`)

Aligned with **C Programming for Problem Solving (`FE1VSEC1`)** — **Xavier Institute of Engineering (XIE), Mahim, Mumbai** (First Year Engineering, Division `E`, Semester `I`, AY `2026–27`):

| ID | Exp | Q# | Title | Comparator | Output Mode | Tests | Practice Marks | Source Status |
|---|---:|---|---|---|---:|---:|---:|---|
| `EXP01-Q01` | 1 | `1.1` | Student Details Display | `norm_ws` | `stdout` | 1 | 10 | `generated` |
| `EXP01-Q02` | 1 | `1.2` | Jogging Track Tile Cost | `float_tol` | `stdout` | 1 | 10 | `generated` |
| `EXP02-Q01` | 2 | `2.1` | Candidate Eligibility | `exact` | `stdout` | 9 | 10 | `generated` |
| `EXP02-Q02` | 2 | `2.2` | Formula Table | `float_tol` | `stdout` | 1 | 10 | `generated` |
| `EXP02-Q03` | 2 | `2.3` | 21 Matchstick Game | `exact` | `stdout` | 4 | 10 | `generated` |
| `EXP02-Q04` | 2 | `2.4` | Star Pattern | `exact` | `stdout` | 1 | 10 | `generated` |
| `EXP03-Q01` | 3 | `3.1` | Range of Numbers | `exact` | `stdout` | 6 | 10 | `generated` |
| `EXP03-Q02` | 3 | `3.2` | Student Class Using Switch | `exact` | `stdout` | 10 | 10 | `generated` |
| `EXP03-Q03` | 3 | `3.3` | Grace Marks Using Switch | `exact` | `stdout` | 12 | 10 | `generated` |
| `EXP04-Q01` | 4 | `4.1` | Simplify and Add Fractions | `exact` | `stdout` | 9 | 10 | `repaired` |
| `EXP04-Q02` | 4 | `4.2` | Prime Number Check | `exact` | `stdout` | 8 | 10 | `repaired` |
| `EXP05-Q01` | 5 | `5.1` | Iterative and Recursive Digit Sum | `exact` | `stdout` | 5 | 10 | `repaired` |
| `EXP05-Q02` | 5 | `5.2` | Fibonacci Series | `norm_ws` | `stdout` | 5 | 10 | `repaired` |
| `EXP05-Q03` | 5 | `5.3` | Recursive Power | `exact` | `stdout` | 7 | 10 | `repaired` |
| `EXP06-Q01` | 6 | `6` | Swap Call by Value and Reference | `exact` | `stdout` | 4 | 10 | `repaired` |
| `EXP07-Q01` | 7 | `7` | Matrix Operations | `norm_ws` | `stdout` | 4 | 10 | `repaired` |
| `EXP08-Q01` | 8 | `8` | Uppercase Registration Details | `norm_ws` | `stdout` | 5 | 10 | `repaired` |
| `EXP09-Q01` | 9 | `9` | Sentence Analysis | `exact` | `stdout` | 6 | 10 | `repaired` |
| `EXP10-Q01` | 10 | `10` | Student Merit List Using Structure | `float_tol` | `stdout` | 4 | 10 | `repaired` |
| `EXP11-Q01` | 11 | `11` | Multiple Results via Pointers | `exact` | `stdout` | 5 | 10 | `repaired` |
| `EXP12-Q01` | 12 | `12` | File Character Shift Cipher | `exact` | `stdout_files` | 5 | 10 | `repaired` |

*(Internal `10`-mark practice scores per challenge are separate from XIE's official `20`-mark mini-project rubric.)*

---

## Author & Documentation

Developed by **First Year Engineering, Division E, Semester I (AY 2026–27)** — **Xavier Institute of Engineering (XIE), Mahim, Mumbai**:

- **Khan Hassan** (Roll No. `05`)

### Documentation Index

- [Architecture Overview](docs/ARCHITECTURE.md)
- [Mini-Project Report (Markdown)](docs/submission/LabCheck_Mini_Project_Report.md)
- [Complete C11 Source Code Appendix](docs/submission/LabCheck_Source_Code_Appendix.md)
- [Viva & Program Logic Study Sheet](docs/submission/VIVA_PROGRAM_LOGIC_STUDY_SHEET.md)
- [Final Submission Checklist](docs/submission/FINAL_SUBMISSION_CHECKLIST.md)
- [M7 Milestone Report](docs/M7_COMPLETION_REPORT.md) | [Captured Screenshots](docs/m7_screenshots/)
