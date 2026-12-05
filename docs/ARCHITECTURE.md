# LabCheck — C Module Architecture Overview

LabCheck is a local offline Linux C11 terminal application built to practise and evaluate the **12 official experiments (21 questions)** of the `FE1VSEC1` C Programming course. Its codebase (`10` `.c` files, `9` `.h` headers, `8,743` total lines) separates interactive screen drawing from compilation, process execution, grading, and storage so that every backend component works cleanly without a terminal UI.

---

## 1. High-Level Structure

```text
  Interactive Path (./build/labcheck)                Headless Path (./build/verify_challenges)
  ===================================                =========================================

          src/main.c                                           src/verify_main.c
              │                                                        │
              ▼                                                        │
          src/app.c  (State Machine)                                   │
         ┌────┴───────────────────────────────────┐                    │
         ▼                                        ▼                    ▼
   Interactive Layer                    Headless Evaluation Core (zero <ncurses.h>)
  ┌─────────────────────┐              ┌────────────────────────────────────────────┐
  │ src/ui.c            │              │ src/challenge.c   (bundle & meta loader)   │
  │  (Sole ncurses file)│              │ src/evaluator.c   (comparators & scoring)  │
  ├─────────────────────┤              │   ├── src/compiler.c        (GCC runner)   │
  │ src/editor.c        │              │   └── src/process_runner.c  (test child)   │
  │  (Vim TTY handoff)  │              └────────────────────────────────────────────┘
  ├─────────────────────┤                                     │
  │ src/storage.c       │                                     ▼
  │  (attempts.tsv log) │                    data/challenges/ + user_data/
  └─────────────────────┘
```

### Core Structural Rules
- **Single ncurses Owner:** Only [`src/ui.c`](../src/ui.c) includes `<ncurses.h>`. All backend modules run in plain POSIX C and can be unit-tested with simple mock stubs.
- **Independent Reference Verifier:** [`src/verify_main.c`](../src/verify_main.c) links only `challenge.o`, `compiler.o`, `process_runner.o`, and `evaluator.o`—never `ui.o`, `app.o`, or `-lncurses`.
- **Direct OS Execution (Zero `/bin/sh`):** External tools (`gcc`, `vim`, and compiled student binaries) always run through `fork()` + `execvp()`/`execv()` argument arrays—never shell command strings (`system()` or `popen()`).

---

## 2. Module-by-Module Guide

| Module & Header | What It Does in Plain Language | Key Functions / Details |
|---|---|---|
| [`include/common.h`](../include/common.h) | Shared constants, path/buffer limits, status enums, and resource-limit structs used by every file. | `TestStatus`, `AttemptStatus`, `ComparatorType`, `ResourceLimits`, `80x24` UI minimum |
| [`src/main.c`](../src/main.c) ([`app.h`](../include/app.h)) | Interactive program entry point; performs startup safety checks before entering the UI loop. | Rejects root (`geteuid() == 0`), checks `isatty()`, verifies `vim` and `gcc` in `PATH`, initializes `user_data/`, calls `app_run()` |
| [`src/app.c`](../src/app.c) ([`app.h`](../include/app.h)) | Controls screen navigation (`CHALLENGE_LIST` ↔ `DETAIL` ↔ `ATTEMPT_RESULT` → `EXIT`) and coordinates Vim edits and test runs. | `app_run()`, `handle_edit_action()`, `handle_evaluate_action()` (rejects empty source files before compile) |
| [`src/ui.c`](../src/ui.c) ([`ui.h`](../include/ui.h)) | Draws the dark ASCII stone-gate startup animation (`14` frames) and `80x24+` RPG HUD screens using `ncurses`. | `ui_show_challenge_list()`, `ui_show_challenge_detail()`, `ui_show_attempt_result()`, `sanitize_segment_to_ascii()`, `ui_suspend_for_child()`, `ui_resume_after_child()` |
| [`src/editor.c`](../src/editor.c) ([`editor.h`](../include/editor.h)) | Creates/checks persistent `.c` files (`0600`) and hands the controlling terminal cleanly to Vim. | `editor_ensure_source_file()`, `editor_open_vim()` (`vim -- <abs_path>`, ignores `SIGINT`/`SIGQUIT` in parent, stays in foreground TTY group) |
| [`src/challenge.c`](../src/challenge.c) ([`challenge.h`](../include/challenge.h)) | Discovers `data/challenges/experiment_NN/QNN/`, parses `meta.cfg`, validates fields, and sorts questions in numeric syllabus order. | `challenge_load_all()`, `challenge_load_bundle()`, traversal/symlink rejection via `O_NOFOLLOW` and `lstat()` |
| [`src/compiler.c`](../src/compiler.c) ([`compiler.h`](../include/compiler.h)) | Compiles a `.c` file to an executable using strict C11 flags and captures bounded GCC error/warning messages. | `compiler_compile()` (`gcc -std=c11 -Wall -Wextra -pedantic -O0 -g -fstack-protector-strong ... -lm`), `5,000 ms` process-group timeout |
| [`src/process_runner.c`](../src/process_runner.c) ([`process_runner.h`](../include/process_runner.h)) | Runs the compiled student binary once per test inside a fresh temporary directory with resource limits and output capture. | `process_runner_run()` (fresh `work/` & external `capture/`, `RLIMIT_AS=256 MiB`, `RLIMIT_FSIZE`, `RLIMIT_CPU`, `1,000 ms` timeout via `kill(-pgid, SIGKILL)`) |
| [`src/evaluator.c`](../src/evaluator.c) ([`evaluator.h`](../include/evaluator.h)) | Compiles once, loops over all bundled test cases, compares outputs/files, and computes attempt verdict and marks. | `evaluator_evaluate_submission()`, comparators `exact` / `norm_ws` / `float_tol`, `memcmp` artifact check (`EXP12` `encrypted.txt`) |
| [`src/storage.c`](../src/storage.c) ([`storage.h`](../include/storage.h)) | Appends scored attempts to `user_data/attempts.tsv` and aggregates best marks and latest status per question. | `storage_append_attempt()` (UTC timestamps, skips `ATTEMPT_INFRA_ERROR`), `storage_load_progress()` (tolerates corrupt lines safely) |
| [`src/verify_main.c`](../src/verify_main.c) | Headless CLI verifier built as `./build/verify_challenges` to validate every challenge bundle's `reference.c`. | Compiles and tests all `21` bundles in an isolated `/tmp` workspace, printing `Overall: 21 bundles, 21 accepted, 0 failed — PASS` |

---

## 3. Data & Execution Flow

1. **Startup:** `main.c` checks privileges, TTY, `vim`, `gcc`, and `user_data/`, then `app_run()` calls `challenge_load_all()` and `storage_load_progress()`.
2. **Editing (`e` key):** `app.c` prepares `user_data/submissions/<ID>.c` (`editor_ensure_source_file`), asks `ui.c` to save mode and `endwin()`, runs Vim cleanly via `editor_open_vim()`, restores terminal dimensions with `ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws)` + `resizeterm()`, and verifies the saved file is non-empty.
3. **Evaluation (`r` key):** `evaluator_evaluate_submission()` calls `compiler_compile()` once. On success, each test case calls `process_runner_run()` inside an isolated temporary `work/` directory (`chdir`) while `stdout`/`stderr` redirect to parent-owned `capture/`. Comparators check `stdout` (plus `encrypted.txt` for `EXP12-Q01`), roll up `AttemptStatus`, compute proportional marks out of `challenge->marks` (`10`), and persist the attempt via `storage_append_attempt()`.

*(Safety Scope Note: Resource limits and process-group termination protect against accidental student infinite loops, crashes, or runaway output—not hostile kernel/privilege exploits—since compiled programs execute under the logged-in non-root UID.)*
