# XAVIER INSTITUTE OF ENGINEERING, MAHIM, MUMBAI

### Mini-Project Report — `FE1VSEC1`: C Programming for Problem Solving

**Project Title:** LabCheck: Local C Programming Practice and Automated Evaluation System  
**Academic Year:** 2026–27 | **Class:** First Year Engineering (`FE`) | **Division:** E | **Semester:** I  
**Mini-project Group Number:** `[To be filled]`  
**Faculty Guide / Faculty Name:** `[To be filled]`  
**Date of Submission:** `[To be filled]`

### Project Group Members

| Roll No. | Student Name |
|---:|---|
| 05 | Khan Hassan |
| 45 | Jatin M. Kambli |
| 27 | Archit Sameer Mhatre |
| 42 | Mayank L. Jadhav |

---

## Mini-Project Evaluation Sheet (XIE Official 20-Mark Rubric)

| Criteria | Below Expectation | Average | Good | Max Marks |
|---|---:|---:|---:|---:|
| On-time Submission (5) | 2 | 3 | 5 | 5 |
| Program Logic Knowledge (10) | 4 | 7 | 10 | 10 |
| Demonstration (5) | 2 | 3 | 5 | 5 |
| **Total** | | | | **20** |

| Roll No. | Student Name | On-time Submission (5) | Program Logic Knowledge (10) | Demonstration (5) | Total (20) | Signature of Faculty |
|---:|---|---:|---:|---:|---:|---|
| 05 | Khan Hassan | | | | | |
| 45 | Jatin M. Kambli | | | | | |
| 27 | Archit Sameer Mhatre | | | | | |
| 42 | Mayank L. Jadhav | | | | | |

> *Note: The 20-mark XIE mini-project evaluation rubric above is completely distinct from LabCheck's internal `10` practice marks awarded per challenge inside the application (`210` total across 21 bundles).*

---

## Mini Project Report – Index

1. [Aim / Objective](#1-aim--objective)
2. [Requirements (Hardware and Software)](#2-requirements-hardware-and-software)
3. [Introduction](#3-introduction)
4. [Brief Description of the Project.](#4-brief-description-of-the-project)
5. [Program Code](#5-program-code)
6. [Output (with Screenshots)](#6-output-with-screenshots)
7. [Conclusion](#7-conclusion)
8. [References.](#8-references)

---

## 1. Aim / Objective

**Aim:** To design, build, verify, and document **LabCheck**, an offline Linux terminal-based C11 practice and automated evaluation environment covering all **12 official practical experiments (21 numbered questions)** prescribed in the First-Year Engineering **C Programming for Problem Solving (`FE1VSEC1`)** course at Xavier Institute of Engineering (XIE).

**Key Objectives:**
1. Present every official practical problem in numeric syllabus order while keeping verbatim **Official Question** text clearly separated from LabCheck's deterministic **I/O Contract** and **Source & Provenance Note**.
2. Integrate **Vim** exclusively as a clean foreground child process (`ncurses` suspend -> edit -> `TIOCGWINSZ`/`resizeterm` resume) backed by persistent `.c` files under `user_data/submissions/`.
3. Automate **C11 compilation** (`gcc -std=c11 -Wall -Wextra -pedantic -O0 -g -fstack-protector-strong ... -lm`) without invoking any shell (`/bin/sh`), surfacing clear compiler diagnostics before test execution.
4. Execute each test case inside a freshly created isolated `work/` directory with POSIX resource caps (`RLIMIT_AS`, `RLIMIT_FSIZE`, `RLIMIT_NOFILE`, `RLIMIT_CPU`) and wall-clock timeouts (`kill(-pgid, SIGKILL)`).
5. Support deterministic evaluation via three stdout comparators (`exact`, `norm_ws`, `float_tol`) plus byte-for-byte generated-file verification (`encrypted.txt` in Experiment 12), proportional internal scoring (`0.00–10.00` per problem), and append-only `attempts.tsv` persistence.
6. Deliver a separate non-ncurses headless verifier (`./build/verify_challenges`) confirming `21/21` reference bundles (`112/112` tests) pass cleanly.

## 2. Requirements (Hardware and Software)

### 2.1 Hardware Requirements

| Component | Minimum Requirement | Tested Reference Specification |
|---|---|---|
| Processor Architecture | 64-bit x86_64 or ARM64 (`aarch64`) CPU | Apple Silicon / Linux ARM64 VM (`aarch64`) |
| System Memory (RAM) | 512 MiB (accommodates 256 MiB test `RLIMIT_AS` + GCC) | >= 2 GiB RAM |
| Free Disk Space | 50 MiB for source, build binaries, and test workspaces | >= 200 MiB free space |
| Display / Terminal | Any terminal emulator supporting `>= 80x24` character grid | XTerm / OrbStack PTY (`80x24` & `112x32` verified) |

### 2.2 Software Requirements

| Layer | Requirement | Verified Version / Details |
|---|---|---|
| Operating System | Linux (POSIX.1-2008 compliant) | Ubuntu 26.04.1 LTS (`aarch64`, glibc 2.43) |
| Compiler Toolchain | GNU GCC (C11 standard + math library `-lm`) | GCC 15.2.0 (`-std=c11 -Wall -Wextra -Wpedantic`) |
| Build System | GNU Make | `Makefile` targets: `all`, `verify-challenges`, `test`, `headers-check` |
| Terminal UI Library | `ncurses` (`libncurses-dev` headers & runtime shared library) | Core `ncurses` (`mvaddnstr`, `init_pair`, `resizeterm`, `clearok`) |
| Integrated Editor | `vim` executable in `PATH` | `/usr/bin/vim` (exclusive; invoked via `vim -- <abs_path>`) |
| Runtime Environment | Non-root user (`geteuid() != 0`) on interactive TTY | Enforced automatically at startup in `src/main.c` |

## 3. Introduction

Learning C programming in First-Year Engineering requires writing syntax-accurate code, tracing edge cases, understanding compiler diagnostics, and formatting standard input/output reliably. In traditional computer laboratory sessions, beginners frequently lose productive time switching manually between syllabus PDFs, ad-hoc test inputs copied by hand, raw compiler flags, and unrecorded terminal runs.

**LabCheck** addresses this gap as a self-contained **C11 + POSIX + ncurses** desktop terminal environment built specifically around XIE's Semester I `FE1VSEC1` practical syllabus. Rather than outsourcing evaluation to a web server or interpreted scripting wrapper, LabCheck itself serves as a real-world systems programming demonstration of all six modules in the C curriculum: formatted console I/O, structured control flow, modular `.h`/`.c` function decomposition and recursion, multi-dimensional and struct arrays, pointer output parameters with dynamic memory cleanup, and verified low-level/buffered file I/O.

### Alignment with `FE1VSEC1` Course Modules (28 Teaching Hours)

| Module | Syllabus Area (`FE1VSEC1`) | Practicals Covered | How LabCheck Applies the Concept Internationally in Code |
|---|---|---|
| Module 1 (4h) | Intro to C, data types, operators, I/O | Exp 1 (`1.1`, `1.2`) | Bounded limits (`common.h`), floating-point score formulas (`evaluator.c`) |
| Module 2 (5h) | `if-else`, `switch`, loops, `break`/`continue` | Exp 2 (`2.1–2.4`), Exp 3 (`3.1–3.3`) | UI/app state machines (`app.c`), status switches (`ui.c`), polling loops (`process_runner.c`) |
| Module 3 (5h) | Functions, recursion, strings | Exp 4 (`4.1–4.2`), Exp 5 (`5.1–5.3`), Exp 8, Exp 9 | Depth-bounded recursive tree deletion (`cleanup_temp_tree`), ASCII string sanitizing (`ui.c`) |
| Module 4 (6h) | Arrays (1D/2D), structures, nested structs | Exp 7 (`Q7`), Exp 10 (`Q10`) | `ChallengeList`, `AttemptResult.tests[]`, nested `ResourceLimits`, 2D ASCII logo arrays |
| Module 5 (4h) | Pointers, dereferencing, dynamic memory | Exp 6 (`Q6`), Exp 11 (`Q11`) | Pointer out-parameters (`*out_rows`, `*out_result`), opaque `UiContext*`, explicit `*_free()` |
| Module 6 (4h) | File reading, writing, updating | Exp 12 (`Q12`) | `meta.cfg` parser (`challenge.c`), append-only `attempts.tsv` (`storage.c`), `memcmp` artifact check |

## 4. Brief Description of the Project.

### 4.1 Modular Software Architecture & Dependency Boundaries

LabCheck splits responsibilities cleanly across **10 C translation units** (`8,091` `.c` lines) and **9 header contracts** (`652` `.h` lines; `8,743` lines total). Only `src/ui.c` includes `<ncurses.h>`, allowing the entire challenge loading, compilation, isolated execution, and grading pipeline to operate headlessly and undergo automated C unit testing.

```text
src/main.c ──► src/app.c (Interactive State Machine)
                 ├── src/ui.c              [Sole <ncurses.h> owner; RPG HUD & ASCII intro]
                 ├── src/editor.c          [POSIX Vim launcher; foreground TTY handoff]
                 ├── src/challenge.c       [meta.cfg parser & traversal-safe bundle loader]
                 ├── src/compiler.c        [Direct execvp("gcc", ...) + process-group timeout]
                 ├── src/evaluator.c       [Test orchestration, comparators & proportional scoring]
                 │     └── src/process_runner.c [fork/execv, rlimits, capture/work isolation]
                 └── src/storage.c         [Append-only attempts.tsv & progress aggregation]

src/verify_main.c ──► challenge.o + compiler.o + process_runner.o + evaluator.o (No ncurses)
```

### 4.2 Interactive Session Lifecycle & Editor/Evaluator Flow

1. **Pre-Flight Checks (`src/main.c`):** Rejects `root` (`geteuid() == 0`), checks interactive `stdin`/`stdout` TTYs, confirms executable `vim` and `gcc` in `PATH`, and prepares `user_data/submissions/` and `user_data/build/`.

2. **Cinematic RPG Interface (`src/ui.c`):** Opens with a 14-frame deterministic ASCII stone gate (`45 ms`/frame, ramp `' .,:;+=*#%@'`, skippable via any keypress), then displays Challenge List, Detail, and Result HUDs calibrated for `>= 80x24` terminals (`Terminal Too Small` guard below `80x24`).

3. **Foreground Vim Handoff (`src/editor.c`):** Creates persistent submission files using `O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW` (`0600`). Before spawning Vim (`vim -- <abs_path>`), ncurses saves state and calls `endwin()`; parent ignores `SIGINT`/`SIGQUIT`; child restores defaults inside the foreground controlling TTY process group; on return, `TIOCGWINSZ` + positive `resizeterm()` + `clearok(curscr, TRUE)` restores layout.

4. **Compilation & Resource-Bounded Execution (`src/compiler.c`, `src/process_runner.c`):** Invokes GCC directly (`execvp`) in a dedicated `setpgid` group (`5,000 ms` timeout via `kill(-pgid, SIGKILL)`). Each passing test executes via `execv()` inside `<work_root>/work/` while parent-owned `<work_root>/capture/` captures bounded `stdout`/`stderr` (`65,536` bytes), applying `RLIMIT_AS=256 MiB`, `RLIMIT_FSIZE=65537`, `RLIMIT_NOFILE=64`, `RLIMIT_CORE=0`, and `RLIMIT_CPU`. Recursive temporary directory deletion (`opendir`/`readdir`/`lstat`/`unlink`/`rmdir`, max depth `16`) avoids shell calls (`rm -rf`).

> **Honest Execution-Safety Disclosure:** These `setrlimit`, file-descriptor closure (`>= 3`), and process-group limits are defensive guardrails against infinite loops, accidental crashes, and runaway disk writes—**not a kernel security sandbox against hostile code**, as compiled binaries run under the logged-in user's UID.

5. **Comparators, Declared File Verification, and Persistence (`src/evaluator.c`, `src/storage.c`):** Supports `exact`, `norm_ws`, and guarded `float_tol` (`strtod` with `0x` rejection, `errno == 0`, consumed-char and `isfinite()` checks, identical non-numeric suffixes). Experiment 12 (`stdout_files`) compares `encrypted.txt` byte-for-byte via `memcmp()`. Scored attempts append 9-column UTC ISO-8601 records into `user_data/attempts.tsv`, intentionally skipping `ATTEMPT_INFRA_ERROR`.

### 4.3 Official Challenge Bank Summary (12 Experiments, 21 Bundles, 112 Tests)

| ID | Exp | Question | Title | Comparator | Output Mode | Tests | Practice Marks | Source Status |
|---|---:|---|---|---|---:|---:|---:|---|
| `EXP01-Q01` | 1 | 1.1 | Student Details Display | `norm_ws` | `stdout` | 1 | 10 | `generated` |
| `EXP01-Q02` | 1 | 1.2 | Jogging Track Tile Cost | `float_tol` | `stdout` | 1 | 10 | `generated` |
| `EXP02-Q01` | 2 | 2.1 | Candidate Eligibility | `exact` | `stdout` | 9 | 10 | `generated` |
| `EXP02-Q02` | 2 | 2.2 | Formula Table | `float_tol` | `stdout` | 1 | 10 | `generated` |
| `EXP02-Q03` | 2 | 2.3 | 21 Matchstick Game | `exact` | `stdout` | 4 | 10 | `generated` |
| `EXP02-Q04` | 2 | 2.4 | Star Pattern | `exact` | `stdout` | 1 | 10 | `generated` |
| `EXP03-Q01` | 3 | 3.1 | Range of Numbers | `exact` | `stdout` | 6 | 10 | `generated` |
| `EXP03-Q02` | 3 | 3.2 | Student Class Using Switch | `exact` | `stdout` | 10 | 10 | `generated` |
| `EXP03-Q03` | 3 | 3.3 | Grace Marks Using Switch | `exact` | `stdout` | 12 | 10 | `generated` |
| `EXP04-Q01` | 4 | 4.1 | Simplify and Add Fractions | `exact` | `stdout` | 9 | 10 | `repaired` |
| `EXP04-Q02` | 4 | 4.2 | Prime Number Check | `exact` | `stdout` | 8 | 10 | `repaired` |
| `EXP05-Q01` | 5 | 5.1 | Iterative and Recursive Digit Sum | `exact` | `stdout` | 5 | 10 | `repaired` |
| `EXP05-Q02` | 5 | 5.2 | Fibonacci Series | `norm_ws` | `stdout` | 5 | 10 | `repaired` |
| `EXP05-Q03` | 5 | 5.3 | Recursive Power | `exact` | `stdout` | 7 | 10 | `repaired` |
| `EXP06-Q01` | 6 | 6 | Swap Call by Value and Reference | `exact` | `stdout` | 4 | 10 | `repaired` |
| `EXP07-Q01` | 7 | 7 | Matrix Operations | `norm_ws` | `stdout` | 4 | 10 | `repaired` |
| `EXP08-Q01` | 8 | 8 | Uppercase Registration Details | `norm_ws` | `stdout` | 5 | 10 | `repaired` |
| `EXP09-Q01` | 9 | 9 | Sentence Analysis | `exact` | `stdout` | 6 | 10 | `repaired` |
| `EXP10-Q01` | 10 | 10 | Student Merit List Using Structure | `float_tol` | `stdout` | 4 | 10 | `repaired` |
| `EXP11-Q01` | 11 | 11 | Multiple Results via Pointers | `exact` | `stdout` | 5 | 10 | `repaired` |
| `EXP12-Q01` | 12 | 12 | File Character Shift Cipher | `exact` | `stdout_files` | 5 | 10 | `repaired` |

**Bank Totals:** `21` challenge bundles (`9` `generated` for Experiments 1–3; `12` `repaired` for Experiments 4–12), `112` test cases, `210` total internal practice marks *(independent from XIE's 20-mark viva/submission rubric)*.

## 5. Program Code

All core C11 implementation files compile with zero warnings under `-D_POSIX_C_SOURCE=200809L -std=c11 -Wall -Wextra -Wpedantic -Werror=implicit-function-declaration -O2`. Below are verified excerpts from every module (`include/common.h` and all 10 `src/*.c` units); the complete verbatim listing (`8,743` C header/source lines + `Makefile`) is preserved in [LabCheck_Source_Code_Appendix.md](LabCheck_Source_Code_Appendix.md).

### 5.1 Shared Constants, Limits, and Status Enumerations (`include/common.h`, Lines 51–108)

Defines fixed structural caps, minimum 80x24 terminal dimensions, per-test and attempt status enums, comparator types, provenance enums, and the `ResourceLimits` structure shared cleanly across every C module.

```c
/* Minimum supported terminal dimensions. */
#define LABCHECK_MIN_TERM_COLS      80
#define LABCHECK_MIN_TERM_ROWS      24

/* Per-test evaluation status. */
typedef enum {
    TEST_PASS = 0,
    TEST_WRONG_ANSWER,
    TEST_RUNTIME_ERROR,
    TEST_TIME_LIMIT_EXCEEDED,
    TEST_OUTPUT_LIMIT_EXCEEDED,
    TEST_FILE_OUTPUT_MISMATCH,
    TEST_INFRA_ERROR
} TestStatus;

/* Attempt-level evaluation roll-up status. */
typedef enum {
    ATTEMPT_COMPILE_ERROR = 0,
    ATTEMPT_ACCEPTED,
    ATTEMPT_PARTIAL,
    ATTEMPT_FAILED,
    ATTEMPT_INFRA_ERROR
} AttemptStatus;

/* Supported stdout comparator modes from meta.cfg. */
typedef enum {
    COMP_EXACT = 0,
    COMP_NORM_WS,
    COMP_FLOAT_TOL
} ComparatorType;

/* Supported input modes from meta.cfg. */
typedef enum {
    INPUT_MODE_STDIN = 0
} InputMode;

/* Supported output verification modes from meta.cfg. */
typedef enum {
    OUTPUT_MODE_STDOUT = 0,
    OUTPUT_MODE_STDOUT_FILES
} OutputMode;

/* Reference solution provenance status from meta.cfg. */
typedef enum {
    SOURCE_PROFESSOR_SUPPLIED = 0,
    SOURCE_REPAIRED,
    SOURCE_GENERATED
} SourceStatus;

/* Resource limits applied to one student test execution. */
typedef struct {
    int timeout_ms;          /* Wall-clock timeout in ms (default 1000). */
    int memory_limit_mb;     /* Address-space limit in MiB (default 256). */
    int output_limit_bytes;  /* Max captured stdout/stderr or generated file bytes (default 65536). */
    int max_open_fds;        /* Open file descriptor limit (default 64). */
} ResourceLimits;

#endif /* LABCHECK_COMMON_H */
```

### 5.2 Interactive Entry Point & Pre-Flight System Guards (`src/main.c`, Lines 1–73)

Implements `--help` CLI parsing, explicit non-root privilege refusal (`geteuid() == 0`), interactive `STDIN`/`STDOUT` TTY checks via `isatty()`, runtime verification of `vim` and `gcc` in `PATH`, `user_data/` initialization, and state-machine entry.

```c
#include "app.h"
#include "compiler.h"
#include "editor.h"
#include "storage.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void print_usage(FILE *stream, const char *prog)
{
    fprintf(stream,
            "Usage: %s [--help]\n\n"
            "LabCheck — Offline C11 Lab Practice Terminal Application\n"
            "Dependencies: interactive TTY, Vim, GCC, and terminal curses runtime.\n"
            "Default paths: data/challenges and user_data.\n",
            (prog != NULL && prog[0] != '\0') ? prog : "labcheck");
}

int main(int argc, char **argv)
{
    AppConfig config;
    char err_buf[LABCHECK_TEST_DETAIL_MAX];

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        print_usage(stdout, argv[0]);
        return 0;
    }
    if (argc != 1) {
        fprintf(stderr, "Error: unsupported arguments.\n");
        print_usage(stderr, argv[0]);
        return 1;
    }

    if (geteuid() == 0) {
        fprintf(stderr,
                "Error: LabCheck must not be run as root. "
                "Please run under a normal user account.\n");
        return 1;
    }

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fprintf(stderr,
                "Error: LabCheck requires an interactive terminal "
                "(both stdin and stdout must be TTYs).\n");
        return 1;
    }

    if (!editor_check_vim_available()) {
        fprintf(stderr,
                "Error: Vim was not found in PATH. "
                "Install Vim on Ubuntu with: sudo apt install vim\n");
        return 1;
    }

    if (!compiler_check_available()) {
        fprintf(stderr,
                "Error: GCC was not found in PATH. "
                "Install build tools on Ubuntu with: sudo apt install build-essential\n");
        return 1;
    }

    config.challenges_dir = "data/challenges";
    config.user_data_dir = "user_data";

    if (storage_init_dirs(config.user_data_dir, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Error: failed to initialize user data directories: %s\n",
                (err_buf[0] != '\0') ? err_buf : "unknown storage error");
        return 1;
    }

    return app_run(&config);
}
```

### 5.3 Application State Machine & Workflow Orchestration (`src/app.c`, Lines 239–369)

Drives `APP_STATE_CHALLENGE_LIST`, `APP_STATE_CHALLENGE_DETAIL`, `APP_STATE_ATTEMPT_RESULT`, and `APP_STATE_EXIT` transitions cleanly without directly calling ncurses or POSIX process primitives.

```c
int app_run(const AppConfig *config)
{
    UiContext *ui = NULL;
    ChallengeList challenges;
    ProgressSummary progress;
    AttemptResult last_attempt;
    char abs_user_data_dir[LABCHECK_DIR_MAX];
    char abs_work_root[LABCHECK_DIR_MAX + 16];
    char attempts_tsv_path[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    char warn_buf[LABCHECK_TEST_DETAIL_MAX];
    AppState state = APP_STATE_CHALLENGE_LIST;
    size_t selected_idx = 0;
    int exit_code = 0;

    memset(&challenges, 0, sizeof(challenges));
    memset(&progress, 0, sizeof(progress));
    memset(&last_attempt, 0, sizeof(last_attempt));
    memset(err_buf, 0, sizeof(err_buf));
    memset(warn_buf, 0, sizeof(warn_buf));

    if (config == NULL || config->challenges_dir == NULL || config->challenges_dir[0] == '\0' ||
        config->user_data_dir == NULL || config->user_data_dir[0] == '\0') {
        fprintf(stderr, "Error: invalid AppConfig.\n");
        return 1;
    }

    if (resolve_abs_dir(config->user_data_dir, abs_user_data_dir, sizeof(abs_user_data_dir)) != 0 ||
        join_two_paths(abs_work_root, sizeof(abs_work_root), abs_user_data_dir, "build") != 0 ||
        join_two_paths(attempts_tsv_path, sizeof(attempts_tsv_path), abs_user_data_dir, "attempts.tsv") != 0) {
        fprintf(stderr, "Error: user_data_dir path exceeds maximum supported bounds.\n");
        return 1;
    }

    if (storage_init_dirs(abs_user_data_dir, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Error: failed to initialize user data directories: %s\n",
                (err_buf[0] != '\0') ? err_buf : "storage init failed");
        return 1;
    }

    ui = ui_create();
    if (ui == NULL) {
        fprintf(stderr, "Error: failed to initialize terminal UI.\n");
        return 1;
    }

    if (challenge_load_all(config->challenges_dir, &challenges, err_buf, sizeof(err_buf)) != 0) {
        ui_show_message(ui, "Challenge Bank Error",
                        (err_buf[0] != '\0') ? err_buf : "Failed to load challenge bundles.",
                        true);
        exit_code = 1;
        goto cleanup;
    }

    if (challenges.count == 0) {
        ui_show_message(ui, "Empty Challenge Bank",
                        "No challenge bundles were found under the configured challenges directory.",
                        false);
        exit_code = 0;
        goto cleanup;
    }

    if (storage_load_progress(attempts_tsv_path, &challenges, &progress,
                              warn_buf, sizeof(warn_buf)) != 0) {
        ui_show_message(ui, "Storage Error",
                        (warn_buf[0] != '\0') ? warn_buf : "Failed to read attempt history.",
                        true);
        memset(&progress, 0, sizeof(progress));
    } else if (warn_buf[0] != '\0') {
        ui_show_message(ui, "History Warning", warn_buf, false);
    }

    while (state != APP_STATE_EXIT) {
        if (selected_idx >= challenges.count) {
            selected_idx = 0;
        }

        if (state == APP_STATE_CHALLENGE_LIST) {
            UiAction act = ui_show_challenge_list(ui, &challenges, &progress, &selected_idx);
            if (act == UI_ACTION_SELECT_CHALLENGE) {
                state = APP_STATE_CHALLENGE_DETAIL;
            } else if (act == UI_ACTION_QUIT || act == UI_ACTION_BACK) {
                state = APP_STATE_EXIT;
            }
        } else if (state == APP_STATE_CHALLENGE_DETAIL) {
            const Challenge *ch = &challenges.items[selected_idx];
            const ChallengeProgress *cp = storage_find_progress(&progress, ch->id);
            char abs_src_path[LABCHECK_PATH_MAX];
            bool has_saved = false;
            UiAction act;

            if (storage_build_submission_path(abs_user_data_dir, ch->id,
                                              abs_src_path, sizeof(abs_src_path),
                                              NULL, 0) == 0) {
                has_saved = is_nonempty_regular_file(abs_src_path);
            }

            act = ui_show_challenge_detail(ui, ch, cp, has_saved);
            if (act == UI_ACTION_BACK) {
                state = APP_STATE_CHALLENGE_LIST;
            } else if (act == UI_ACTION_QUIT) {
                state = APP_STATE_EXIT;
            } else if (act == UI_ACTION_EDIT_VIM) {
                handle_edit_action(ui, ch, abs_user_data_dir);
            } else if (act == UI_ACTION_RUN_EVALUATION) {
                if (handle_evaluate_action(ui, ch, &challenges,
                                           abs_user_data_dir, abs_work_root,
                                           attempts_tsv_path, &progress,
                                           &last_attempt)) {
                    state = APP_STATE_ATTEMPT_RESULT;
                }
            }
        } else if (state == APP_STATE_ATTEMPT_RESULT) {
            const Challenge *ch = &challenges.items[selected_idx];
            UiAction act = ui_show_attempt_result(ui, ch, &last_attempt);
            if (act == UI_ACTION_BACK) {
                state = APP_STATE_CHALLENGE_DETAIL;
            } else if (act == UI_ACTION_SELECT_CHALLENGE) {
                state = APP_STATE_CHALLENGE_LIST;
            } else if (act == UI_ACTION_QUIT) {
                state = APP_STATE_EXIT;
            }
        }
    }

cleanup:
    attempt_result_free(&last_attempt);
    challenge_list_free(&challenges);
    ui_destroy(ui);
    return exit_code;
}
```

### 5.4 Terminal UI Suspend/Resume & Segmented HUD Meters (`src/ui.c`, Lines 944–976)

Suspends ncurses before child Vim handoff (`def_prog_mode()` + `endwin()`), then restores terminal state via `ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws)` and positive `resizeterm()` dimensions—avoiding `resize_term(0, 0)` freezes.

```c
int ui_suspend_for_child(UiContext *ui)
{
    if (ui == NULL || !ui->initialized) {
        return -1;
    }
    if (def_prog_mode() == ERR) {
        return -1;
    }
    if (endwin() == ERR) {
        return -1;
    }
    return 0;
}

int ui_resume_after_child(UiContext *ui)
{
    struct winsize ws;

    if (ui == NULL || !ui->initialized) {
        return -1;
    }
    if (reset_prog_mode() == ERR) {
        return -1;
    }
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 &&
        ws.ws_row > 0 && ws.ws_col > 0) {
        (void)resizeterm((int)ws.ws_row, (int)ws.ws_col);
    }
    (void)curs_set(0);
    (void)clearok(curscr, TRUE);
    (void)refresh();
    return 0;
}
```

### 5.4b Procedural Segmented RPG Meter Helper (`src/ui.c`, Lines 471–507)

Renders fractional progress and marks ratios as bracketed segmented bars (`[|||||:....:....]`) clipped cleanly within dynamic terminal column widths.

```c
static void draw_segmented_meter(const UiContext *ui,
                                 int row,
                                 int col,
                                 int inner_segs,
                                 double ratio,
                                 int fill_pair)
{
    int filled;

    if (inner_segs < 4) {
        inner_segs = 4;
    }
    if (ratio < 0.0) {
        ratio = 0.0;
    } else if (ratio > 1.0) {
        ratio = 1.0;
    }
    filled = (int)((ratio * (double)inner_segs) + 0.5);
    if (filled > inner_segs) {
        filled = inner_segs;
    }
    if (ratio > 0.0 && filled == 0) {
        filled = 1;
    }

    draw_clipped_line(row, col, col + 1, "[", ui_attr(ui, PAIR_DIM, A_DIM));
    for (int i = 0; i < inner_segs; i++) {
        if (i < filled) {
            draw_clipped_line(row, col + 1 + i, col + 2 + i, "|", ui_attr(ui, fill_pair, A_BOLD));
        } else {
            char ch = ((i + 1) % 5 == 0 && i + 1 < inner_segs) ? ':' : '.';
            char s[2] = { ch, '\0' };
            draw_clipped_line(row, col + 1 + i, col + 2 + i, s, ui_attr(ui, PAIR_DIM, A_DIM));
        }
    }
    draw_clipped_line(row, col + 1 + inner_segs, col + 2 + inner_segs, "]", ui_attr(ui, PAIR_DIM, A_DIM));
}
```

### 5.5 Exclusive Foreground Vim Editor Handoff (`src/editor.c`, Lines 273–412)

Records pre-edit `stat` metadata, temporarily ignores `SIGINT`/`SIGQUIT` in the parent while restoring defaults in the child, keeps Vim inside LabCheck's foreground controlling process group, closes inherited FDs >= 3, and executes `vim -- <path>` via `execvp()`.

```c
int editor_open_vim(const char *abs_source_path,
                    EditorResult *out_result)
{
    struct stat pre_st;
    struct stat post_st;
    bool had_pre = false;
    int err_pipe[2] = {-1, -1};
    struct sigaction ign_sa;
    struct sigaction old_int;
    struct sigaction old_quit;
    pid_t pid;
    int child_errno = 0;
    size_t pipe_bytes = 0;
    bool pipe_read_err = false;
    int status = 0;
    pid_t waited;
    int wait_errno = 0;
    bool restore_failed = false;

    if (out_result == NULL) {
        return -1;
    }
    init_editor_result(out_result);

    if (!is_valid_abs_path(abs_source_path)) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Invalid absolute source file path");
        return -1;
    }

    if (stat(abs_source_path, &pre_st) == 0 && S_ISREG(pre_st.st_mode)) {
        had_pre = true;
    }

    if (pipe(err_pipe) != 0) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to create exec status pipe: %s", strerror(errno));
        return -1;
    }
    if (fcntl(err_pipe[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(err_pipe[1], F_SETFD, FD_CLOEXEC) != 0) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to configure exec status pipe: %s", strerror(errno));
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        return -1;
    }

    memset(&ign_sa, 0, sizeof(ign_sa));
    ign_sa.sa_handler = SIG_IGN;
    (void)sigemptyset(&ign_sa.sa_mask);

    if (sigaction(SIGINT, &ign_sa, &old_int) != 0) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to ignore SIGINT: %s", strerror(errno));
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        return -1;
    }
    if (sigaction(SIGQUIT, &ign_sa, &old_quit) != 0) {
        int saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to ignore SIGQUIT: %s", strerror(saved));
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        return -1;
    }

    pid = fork();
    if (pid < 0) {
        int saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        (void)sigaction(SIGQUIT, &old_quit, NULL);
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        set_msg(out_result->message, sizeof(out_result->message),
                "fork() failed: %s", strerror(saved));
        return -1;
    }

    if (pid == 0) {
        /* Keep Vim in LabCheck's foreground process group for terminal access. */
        char path_buf[LABCHECK_PATH_MAX];
        char arg_vim[] = "vim";
        char arg_dashdash[] = "--";
        char *const argv[] = { arg_vim, arg_dashdash, path_buf, NULL };
        struct sigaction dfl_sa;

        (void)close(err_pipe[0]);

        memset(&dfl_sa, 0, sizeof(dfl_sa));
        dfl_sa.sa_handler = SIG_DFL;
        (void)sigemptyset(&dfl_sa.sa_mask);
        if (sigaction(SIGINT, &dfl_sa, NULL) != 0 ||
            sigaction(SIGQUIT, &dfl_sa, NULL) != 0) {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        if (strlen(abs_source_path) >= sizeof(path_buf)) {
            int e = ENAMETOOLONG;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }
        memcpy(path_buf, abs_source_path, strlen(abs_source_path) + 1U);

        close_inherited_fds_except(err_pipe[1]);

        (void)execvp("vim", argv);
        {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
        }
        _exit(127);
    }

    (void)close(err_pipe[1]);
    if (read_exact_or_eof(err_pipe[0], &child_errno, sizeof(child_errno), &pipe_bytes) != 0) {
        child_errno = errno;
        pipe_bytes = 0;
        pipe_read_err = true;
    }
    (void)close(err_pipe[0]);

    do {
        waited = waitpid(pid, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited != pid) {
        wait_errno = errno;
    }

    if (sigaction(SIGINT, &old_int, NULL) != 0) {
        restore_failed = true;
    }
    if (sigaction(SIGQUIT, &old_quit, NULL) != 0) {
        restore_failed = true;
    }

```

### 5.6 Traversal-Safe Challenge Bundle Loader (`src/challenge.c`, Lines 943–1057)

Zero-initializes the `Challenge` record, parses `meta.cfg` strictly, reads `problem.txt` and `source_note.txt`, resolves bounded paths for sample cases and up to 32 hidden tests, and ensures partial-load cleanup on any failure.

```c
int challenge_load_bundle(const char *bundle_dir,
                          const char *rel_dir,
                          Challenge *out_challenge,
                          char *err_buf,
                          size_t err_buf_size)
{
    SeenMetaKeys seen;
    size_t bdir_len;

    if (bundle_dir == NULL || bundle_dir[0] == '\0' || out_challenge == NULL) {
        set_err(err_buf, err_buf_size, "Invalid arguments to challenge_load_bundle");
        return -1;
    }

    memset(out_challenge, 0, sizeof(*out_challenge));
    memset(&seen, 0, sizeof(seen));

    bdir_len = strlen(bundle_dir);
    if (bdir_len >= sizeof(out_challenge->bundle_dir)) {
        set_err(err_buf, err_buf_size, "bundle_dir exceeds LABCHECK_PATH_MAX");
        return -1;
    }
    memcpy(out_challenge->bundle_dir, bundle_dir, bdir_len + 1);

    if (rel_dir != NULL && rel_dir[0] != '\0') {
        size_t rlen = strlen(rel_dir);
        if (rlen >= sizeof(out_challenge->rel_dir)) {
            set_err(err_buf, err_buf_size, "rel_dir exceeds LABCHECK_REL_PATH_MAX");
            return -1;
        }
        memcpy(out_challenge->rel_dir, rel_dir, rlen + 1);
    }

    if (parse_meta_cfg(bundle_dir, out_challenge, &seen, err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (read_bundle_text_file(bundle_dir, "problem.txt", &out_challenge->problem_text,
                              err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (read_bundle_text_file(bundle_dir, "source_note.txt", &out_challenge->source_note,
                              err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (join_path(out_challenge->reference_path, sizeof(out_challenge->reference_path),
                  out_challenge->bundle_dir, out_challenge->reference_rel_path) != 0) {
        set_err(err_buf, err_buf_size, "Resolved reference_path too long");
        challenge_free(out_challenge);
        return -1;
    }

    for (int i = 0; i < out_challenge->sample_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        ChallengeSample *s = &out_challenge->samples[i];

        s->index = i + 1;
        snprintf(rel_in, sizeof(rel_in), "samples/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "samples/%02d.out", i + 1);

        if (join_path(s->input_path, sizeof(s->input_path), out_challenge->bundle_dir, rel_in) != 0 ||
            join_path(s->expected_path, sizeof(s->expected_path), out_challenge->bundle_dir, rel_out) != 0) {
            set_err(err_buf, err_buf_size, "Sample path exceeds LABCHECK_PATH_MAX");
            challenge_free(out_challenge);
            return -1;
        }
        if (read_bundle_text_file(bundle_dir, rel_in, &s->input_text, err_buf, err_buf_size) != 0 ||
            read_bundle_text_file(bundle_dir, rel_out, &s->expected_text, err_buf, err_buf_size) != 0) {
            challenge_free(out_challenge);
            return -1;
        }
    }

    for (int i = 0; i < out_challenge->test_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        ChallengeTestCase *tc = &out_challenge->tests[i];

        tc->index = i + 1;
        snprintf(rel_in, sizeof(rel_in), "tests/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "tests/%02d.out", i + 1);

        if (join_path(tc->input_path, sizeof(tc->input_path), out_challenge->bundle_dir, rel_in) != 0 ||
            join_path(tc->expected_stdout_path, sizeof(tc->expected_stdout_path),
                      out_challenge->bundle_dir, rel_out) != 0) {
            set_err(err_buf, err_buf_size, "Test path exceeds LABCHECK_PATH_MAX");
            challenge_free(out_challenge);
            return -1;
        }

        if (out_challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            char rel_files[LABCHECK_REL_PATH_MAX];
            snprintf(rel_files, sizeof(rel_files), "tests/%02d.files", i + 1);
            if (join_path(tc->expected_files_dir, sizeof(tc->expected_files_dir),
                          out_challenge->bundle_dir, rel_files) != 0) {
                set_err(err_buf, err_buf_size, "Test files dir path exceeds LABCHECK_PATH_MAX");
                challenge_free(out_challenge);
                return -1;
            }
        }
    }

    if (challenge_validate_bundle(out_challenge, err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    return 0;
}
```

### 5.7 Direct GCC Subprocess Compilation & Process-Group Timeout (`src/compiler.c`, Lines 479–576)

Forks GCC into its own process group (`setpgid`), redirects stdin/stdout/stderr to bounded diagnostic files, uses a close-on-exec error pipe for exec reporting, closes inherited FDs >= 3, and invokes `gcc -std=c11 -Wall -Wextra -pedantic -O0 -g -fstack-protector-strong ... -lm` without `/bin/sh`.

```c
    pid = fork();
    if (pid < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (pid == 0) {
        /* Child: isolate into its own process group so timeouts kill cc1/ld too. */
        char arg_gcc[] = "gcc";
        char arg_std[] = "-std=c11";
        char arg_wall[] = "-Wall";
        char arg_wextra[] = "-Wextra";
        char arg_pedantic[] = "-pedantic";
        char arg_o0[] = "-O0";
        char arg_g[] = "-g";
        char arg_ssp[] = "-fstack-protector-strong";
        char arg_o[] = "-o";
        char arg_lm[] = "-lm";
        char *const argv[] = {
            arg_gcc, arg_std, arg_wall, arg_wextra, arg_pedantic,
            arg_o0, arg_g, arg_ssp, src_buf, arg_o, out_buf, arg_lm, NULL
        };

        (void)close(err_pipe[0]);
        if (setpgid(0, 0) != 0) {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(127);
        }

        while (dup2(devnull_fd, STDIN_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
        }
        while (dup2(out_fd, STDOUT_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
        }
        while (dup2(err_fd, STDERR_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
        }

        close_inherited_fds_except(err_pipe[1]);

        (void)execvp("gcc", argv);
        {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
        }
        _exit(127);
    }

    /* Parent: close child-side pipe and race-fix process group assignment. */
    (void)close(err_pipe[1]);
    err_pipe[1] = -1;
    (void)close(devnull_fd);
    devnull_fd = -1;
    (void)close(out_fd);
    out_fd = -1;
    (void)close(err_fd);
    err_fd = -1;

    if (setpgid(pid, pid) != 0) {
        if (errno != EACCES && errno != ESRCH) {
            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
            }
            out_result->infra_error = true;
            goto cleanup;
        }
    }

    if (read_exact_or_eof(err_pipe[0], &child_errno, sizeof(child_errno), &pipe_bytes) != 0) {
        (void)kill(-pid, SIGKILL);
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
        }
        out_result->infra_error = true;
        goto cleanup;
    }
    (void)close(err_pipe[0]);
    err_pipe[0] = -1;

    if (pipe_bytes > 0) {
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
        }
        out_result->infra_error = true;
        goto cleanup;
    }
```

### 5.8 Resource Limits & Wall-Clock Polling in Process Runner (`src/process_runner.c`, Lines 224–297)

Applies POSIX `setrlimit()` constraints in child processes (`RLIMIT_AS`, `RLIMIT_FSIZE`, `RLIMIT_NOFILE`, `RLIMIT_CORE=0`, `RLIMIT_CPU`) and polls `waitpid(..., WNOHANG)` against `CLOCK_MONOTONIC`, terminating the entire child process group via `kill(-pid, SIGKILL)` on timeout.

```c
static int apply_rlimit(int resource, rlim_t val)
{
    struct rlimit rl;
    rl.rlim_cur = val;
    rl.rlim_max = val;
    return setrlimit(resource, &rl);
}

static int wait_child_with_timeout(pid_t pid,
                                   long timeout_ms,
                                   const struct timespec *t_start,
                                   int *out_status,
                                   bool *out_timed_out,
                                   long *out_elapsed_ms)
{
    struct timespec deadline = *t_start;
    int status = 0;

    add_ms_to_timespec(&deadline, timeout_ms);
    *out_timed_out = false;

    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            struct timespec t_end;
            if (clock_gettime(CLOCK_MONOTONIC, &t_end) == 0) {
                *out_elapsed_ms = elapsed_ms_between(t_start, &t_end);
            }
            *out_status = status;
            return 0;
        }
        if (w == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
            }
            return -1;
        }

        if (timespec_reached(&now, &deadline)) {
            *out_timed_out = true;
            if (kill(-pid, SIGKILL) != 0 && errno != ESRCH) {
                while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
                }
                return -1;
            }
            for (;;) {
                pid_t reaped = waitpid(pid, &status, 0);
                if (reaped == pid) {
                    break;
                }
                if (reaped == -1 && errno == EINTR) {
                    continue;
                }
                return -1;
            }
            struct timespec t_end;
            if (clock_gettime(CLOCK_MONOTONIC, &t_end) == 0) {
                *out_elapsed_ms = elapsed_ms_between(t_start, &t_end);
            }
            *out_status = status;
            return 0;
        }

        sleep_poll_interval(&now, &deadline);
    }
}
```

### 5.8b Isolated Child Execution Environment (`work/` vs `capture/`) (`src/process_runner.c`, Lines 736–803)

Demonstrates `dup2()` stdio redirection into parent-owned `capture/`, `chdir(work_dir)` for generated artifacts such as `encrypted.txt`, descriptor hygiene, rlimit enforcement, and direct `execv()` without shell lookup.

```c
    if (pid == 0) {
        char *const argv[] = { bin_buf, NULL };
        const char *fail_msg = NULL;

        (void)close(err_pipe[0]);
        if (setpgid(0, 0) != 0) {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        while (dup2(stdin_fd, STDIN_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
        }
        while (dup2(stdout_fd, STDOUT_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
        }
        while (dup2(stderr_fd, STDERR_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
        }

        if (chdir(work_dir) != 0) {
            int e = errno;
            fail_msg = "labcheck: child chdir failed\n";
            (void)write_all_fd(STDERR_FILENO, fail_msg, strlen(fail_msg));
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        close_inherited_fds_except(err_pipe[1]);

        if (apply_rlimit(RLIMIT_AS, rlim_as) != 0 ||
            apply_rlimit(RLIMIT_FSIZE, rlim_fsize) != 0 ||
            apply_rlimit(RLIMIT_NOFILE, rlim_nofile) != 0 ||
            apply_rlimit(RLIMIT_CORE, 0) != 0 ||
            apply_rlimit(RLIMIT_CPU, rlim_cpu) != 0) {
            int e = errno;
            fail_msg = "labcheck: child setrlimit failed\n";
            (void)write_all_fd(STDERR_FILENO, fail_msg, strlen(fail_msg));
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        (void)execv(bin_buf, argv);
        {
            int e = errno;
            const char *prefix = "labcheck: execv failed: ";
            const char *err_str = strerror(e);
            (void)write_all_fd(STDERR_FILENO, prefix, strlen(prefix));
            (void)write_all_fd(STDERR_FILENO, err_str, strlen(err_str));
            (void)write_all_fd(STDERR_FILENO, "\n", 1U);
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
        }
        _exit(127);
    }

```

### 5.9 Roll-Up Verdict Classification, Marks & Declared File Verification (`src/evaluator.c`, Lines 657–760)

Rolls up test counts into `AttemptStatus`, computes proportional `challenge->marks` scores dynamically (`marks * passed / total`), and validates `EXP12-Q01` generated files byte-for-byte via `memcmp()`.

```c
AttemptStatus evaluator_rollup_status(bool compile_ok,
                                      bool infra_error,
                                      int passed_tests,
                                      int total_tests)
{
    if (infra_error) {
        return ATTEMPT_INFRA_ERROR;
    }
    if (!compile_ok) {
        return ATTEMPT_COMPILE_ERROR;
    }
    if (total_tests <= 0 || passed_tests < 0 || passed_tests > total_tests) {
        return ATTEMPT_INFRA_ERROR;
    }
    if (passed_tests == total_tests) {
        return ATTEMPT_ACCEPTED;
    }
    if (passed_tests > 0) {
        return ATTEMPT_PARTIAL;
    }
    return ATTEMPT_FAILED;
}

double evaluator_compute_marks(int max_marks, int passed_tests, int total_tests)
{
    if (max_marks <= 0 || total_tests <= 0 || passed_tests <= 0) {
        return 0.0;
    }
    if (passed_tests >= total_tests) {
        return (double)max_marks;
    }
    return ((double)max_marks * (double)passed_tests) / (double)total_tests;
}

static void evaluate_declared_artifacts(const Challenge *challenge,
                                        const ChallengeTestCase *tc,
                                        const ProcessRunResult *rres,
                                        size_t max_file_bytes,
                                        TestResult *tr,
                                        bool *out_infra_err)
{
    if (rres->artifact_count != challenge->file_check_count) {
        tr->status = TEST_INFRA_ERROR;
        *out_infra_err = true;
        set_buf_msg(tr->detail, sizeof(tr->detail),
                    "Artifact count mismatch from runner");
        return;
    }

    for (int f = 0; f < challenge->file_check_count; f++) {
        const CapturedArtifact *art = &rres->artifacts[f];
        char *exp_file_buf = NULL;
        size_t exp_file_len = 0;

        if (!art->exists) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Missing output file '%s'", challenge->file_checks[f]);
            return;
        }
        if (!art->is_regular_file) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output file '%s' is not a regular file",
                        challenge->file_checks[f]);
            return;
        }
        if (art->size_exceeded || art->data == NULL) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output file '%s' could not be captured",
                        challenge->file_checks[f]);
            return;
        }

        if (read_expected_artifact_file(tc->expected_files_dir,
                                        challenge->file_checks[f],
                                        max_file_bytes,
                                        &exp_file_buf,
                                        &exp_file_len) != 0) {
            tr->status = TEST_INFRA_ERROR;
            *out_infra_err = true;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Failed to read expected file '%s'",
                        challenge->file_checks[f]);
            return;
        }

        if (art->data_len != exp_file_len ||
            (exp_file_len > 0 && memcmp(art->data, exp_file_buf, exp_file_len) != 0)) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "File '%s' content mismatch (expected %zu bytes, got %zu bytes)",
                        challenge->file_checks[f], exp_file_len, art->data_len);
            free(exp_file_buf);
            return;
        }

        free(exp_file_buf);
    }

    tr->status = TEST_PASS;
    set_buf_msg(tr->detail, sizeof(tr->detail), "Passed (%ld ms)", tr->elapsed_ms);
}
```

### 5.10 Append-Only Local Progress Persistence (`attempts.tsv`) (`src/storage.c`, Lines 488–616)

Rejects `ATTEMPT_INFRA_ERROR` records so host failures never corrupt scores, formats 9-column tab-separated records with `gmtime_r()` UTC timestamps, verifies `lstat`/`fstat` with `O_NOFOLLOW`, and appends with `0600` permissions.

```c
int storage_append_attempt(const char *attempts_tsv_path,
                           const AttemptRecord *record,
                           char *err_buf,
                           size_t err_buf_size)
{
    const char *status_str;
    struct tm tm_utc;
    char ts_buf[32];
    char line[LABCHECK_TSV_LINE_MAX];
    double marks;
    int written;
    struct stat lst;
    struct stat fst;
    int fd;

    if (err_buf != NULL && err_buf_size > 0) {
        err_buf[0] = '\0';
    }
    if (attempts_tsv_path == NULL || attempts_tsv_path[0] == '\0' ||
        has_control_chars(attempts_tsv_path) ||
        strlen(attempts_tsv_path) >= LABCHECK_PATH_MAX || record == NULL) {
        set_msg(err_buf, err_buf_size, "Invalid storage append arguments");
        return -1;
    }

    if (!is_valid_challenge_id(record->challenge_id)) {
        set_msg(err_buf, err_buf_size, "Invalid challenge_id in attempt record");
        return -1;
    }
    if (record->attempt_no < 1 || record->timestamp < 0) {
        set_msg(err_buf, err_buf_size, "Invalid attempt_no or timestamp");
        return -1;
    }

    status_str = attempt_status_to_tsv_str(record->status);
    if (status_str == NULL) {
        set_msg(err_buf, err_buf_size,
                "Refusing to persist non-student or invalid attempt status");
        return -1;
    }

    if (record->total_tests < 1 || record->passed_tests < 0 ||
        record->passed_tests > record->total_tests || record->max_marks < 1 ||
        !isfinite(record->earned_marks) || record->earned_marks < 0.0 ||
        record->earned_marks > (double)record->max_marks) {
        set_msg(err_buf, err_buf_size, "Invalid test counts or marks in attempt record");
        return -1;
    }
    if (record->status == ATTEMPT_COMPILE_ERROR &&
        (record->passed_tests != 0 || record->earned_marks != 0.0)) {
        set_msg(err_buf, err_buf_size,
                "Compile error attempt must have zero passed tests and zero marks");
        return -1;
    }
    if (!is_safe_rel_path(record->source_rel_path)) {
        set_msg(err_buf, err_buf_size, "Invalid relative source_rel_path");
        return -1;
    }

    if (gmtime_r(&record->timestamp, &tm_utc) == NULL) {
        set_msg(err_buf, err_buf_size, "Failed to convert timestamp to UTC");
        return -1;
    }
    if (tm_utc.tm_year + 1900 < 1970) {
        set_msg(err_buf, err_buf_size, "Timestamp year before 1970 unsupported");
        return -1;
    }
    written = snprintf(ts_buf, sizeof(ts_buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                       tm_utc.tm_year + 1900, tm_utc.tm_mon + 1, tm_utc.tm_mday,
                       tm_utc.tm_hour, tm_utc.tm_min, tm_utc.tm_sec);
    if (written != 20) {
        set_msg(err_buf, err_buf_size, "Failed to format UTC timestamp");
        return -1;
    }

    marks = (record->earned_marks == 0.0) ? 0.0 : record->earned_marks;
    written = snprintf(line, sizeof(line),
                       "%s\t%s\t%d\t%s\t%d\t%d\t%.2f\t%d\t%s\n",
                       ts_buf,
                       record->challenge_id,
                       record->attempt_no,
                       status_str,
                       record->passed_tests,
                       record->total_tests,
                       marks,
                       record->max_marks,
                       record->source_rel_path);
    if (written <= 0 || (size_t)written >= sizeof(line)) {
        set_msg(err_buf, err_buf_size, "Attempt TSV record exceeds maximum line length");
        return -1;
    }

    if (lstat(attempts_tsv_path, &lst) == 0) {
        if (!S_ISREG(lst.st_mode)) {
            set_msg(err_buf, err_buf_size,
                    "Refusing non-regular or symlink attempts.tsv");
            return -1;
        }
    } else if (errno != ENOENT) {
        set_msg(err_buf, err_buf_size,
                "Failed to inspect attempts.tsv: %s", strerror(errno));
        return -1;
    }

    fd = open(attempts_tsv_path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0600);
    if (fd < 0) {
        set_msg(err_buf, err_buf_size,
                "Failed to open attempts.tsv for append: %s", strerror(errno));
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode)) {
        (void)close(fd);
        set_msg(err_buf, err_buf_size, "Opened attempts.tsv is not a regular file");
        return -1;
    }
    if (write_all_fd(fd, line, (size_t)written) != 0) {
        int saved = errno;
        (void)close(fd);
        set_msg(err_buf, err_buf_size,
                "Failed to write to attempts.tsv: %s", strerror(saved));
        return -1;
    }
    if (close(fd) != 0) {
        set_msg(err_buf, err_buf_size,
                "Failed to close attempts.tsv: %s", strerror(errno));
        return -1;
    }
    return 0;
}
```

### 5.11 Headless Challenge Verifier Entry Point (`src/verify_main.c`, Lines 203–339)

Executes outside ncurses under `make verify-challenges`, compiling and verifying all 21 official `reference.c` bundles inside an isolated temporary root and printing `Overall: 21 bundles, 21 accepted, 0 failed — PASS`.

```c
int main(int argc, char **argv)
{
    const char *challenges_root = "data/challenges";
    char cwd[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    ChallengeList list;
    char temp_template[] = "/tmp/labcheck-verify-XXXXXX";
    char *temp_root = NULL;
    bool temp_created = false;
    size_t accepted_count = 0;
    size_t failed_count = 0;
    bool cleanup_ok = true;
    int cleanup_errno = 0;
    int exit_code = 1;

    memset(&list, 0, sizeof(list));
    memset(err_buf, 0, sizeof(err_buf));

    if (argc == 2) {
        if (argv[1][0] == '\0') {
            fprintf(stderr, "Usage: %s [challenges_root]\n", argv[0]);
            return 1;
        }
        challenges_root = argv[1];
    } else if (argc > 2) {
        fprintf(stderr, "Usage: %s [challenges_root]\n", argv[0]);
        return 1;
    }

    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        fprintf(stderr, "Verification failed: getcwd() failed: %s\n", strerror(errno));
        return 1;
    }

    if (challenge_load_all(challenges_root, &list, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Verification failed: %s\n",
                (err_buf[0] != '\0') ? err_buf : "failed to load challenge bundles");
        challenge_list_free(&list);
        return 1;
    }

    if (list.count == 0) {
        fprintf(stderr, "Verification failed: no challenge bundles found in '%s'\n",
                challenges_root);
        challenge_list_free(&list);
        return 1;
    }

    temp_root = mkdtemp(temp_template);
    if (temp_root == NULL) {
        fprintf(stderr, "Verification failed: mkdtemp() failed: %s\n", strerror(errno));
        challenge_list_free(&list);
        return 1;
    }
    temp_created = true;

    for (size_t i = 0; i < list.count; i++) {
        const Challenge *ch = &list.items[i];
        char abs_src[LABCHECK_PATH_MAX];
        char bin_path[LABCHECK_PATH_MAX];
        char bin_name[48];
        AttemptResult res;
        int eval_rc;
        const char *compile_state;

        if (resolve_abs_path(cwd, ch->reference_path, abs_src, sizeof(abs_src)) != 0) {
            printf("%s  compile=INFRA_ERROR  tests=0/%d  status=%s\n",
                   ch->id, ch->test_count,
                   evaluator_attempt_status_str(ATTEMPT_INFRA_ERROR));
            printf("  [%s] detail: reference source path exceeds LABCHECK_PATH_MAX\n", ch->id);
            failed_count++;
            continue;
        }

        if (snprintf(bin_name, sizeof(bin_name), "ref_%zu", i) < 0 ||
            join_two_paths(bin_path, sizeof(bin_path), temp_root, bin_name) != 0) {
            printf("%s  compile=INFRA_ERROR  tests=0/%d  status=%s\n",
                   ch->id, ch->test_count,
                   evaluator_attempt_status_str(ATTEMPT_INFRA_ERROR));
            printf("  [%s] detail: output binary path overflow\n", ch->id);
            failed_count++;
            continue;
        }

        eval_rc = evaluator_evaluate_submission(ch, abs_src, bin_path, temp_root, &res);

        if (unlink(bin_path) != 0 && errno != ENOENT) {
            cleanup_ok = false;
            if (cleanup_errno == 0) {
                cleanup_errno = errno;
            }
        }

        if (eval_rc != 0 || res.status == ATTEMPT_INFRA_ERROR) {
            compile_state = "INFRA_ERROR";
        } else if (res.status == ATTEMPT_COMPILE_ERROR) {
            compile_state = "FAIL";
        } else {
            compile_state = "PASS";
        }

        printf("%s  compile=%s  tests=%d/%d  status=%s\n",
               ch->id,
               compile_state,
               res.passed_tests,
               res.total_tests,
               evaluator_attempt_status_str(res.status));

        if (eval_rc == 0 && res.status == ATTEMPT_ACCEPTED) {
            accepted_count++;
        } else {
            failed_count++;
            print_failure_details(ch, &res);
        }

        attempt_result_free(&res);
    }

    if (temp_created) {
        if (cleanup_temp_tree(temp_root, 0, &cleanup_errno) != 0) {
            cleanup_ok = false;
            fprintf(stderr, "Verification cleanup failed for '%s': %s\n",
                    temp_root, strerror(cleanup_errno));
        }
    }

    challenge_list_free(&list);

    printf("Overall: %zu bundles, %zu accepted, %zu failed — %s\n",
           accepted_count + failed_count,
           accepted_count,
           failed_count,
           (failed_count == 0 && cleanup_ok) ? "PASS" : "FAIL");

    exit_code = (failed_count == 0 && cleanup_ok) ? 0 : 1;
    return exit_code;
}
```

## 6. Output (with Screenshots)

### 6.1 Headless Build, Reference Verification & Unit Test Outputs

```text
$ make clean && make headers-check && make all && make verify-challenges
gcc -D_POSIX_C_SOURCE=200809L -Iinclude -std=c11 -Wall -Wextra -Wpedantic \
    -Werror=implicit-function-declaration -O2 ...
# (All 9 headers, all 10 source files, and both targets built cleanly with 0 warnings)

$ ./build/verify_challenges
EXP01-Q01  compile=PASS  tests=1/1  status=ACCEPTED
EXP01-Q02  compile=PASS  tests=1/1  status=ACCEPTED
EXP02-Q01  compile=PASS  tests=9/9  status=ACCEPTED
EXP02-Q02  compile=PASS  tests=1/1  status=ACCEPTED
EXP02-Q03  compile=PASS  tests=4/4  status=ACCEPTED
EXP02-Q04  compile=PASS  tests=1/1  status=ACCEPTED
EXP03-Q01  compile=PASS  tests=6/6  status=ACCEPTED
EXP03-Q02  compile=PASS  tests=10/10  status=ACCEPTED
EXP03-Q03  compile=PASS  tests=12/12  status=ACCEPTED
EXP04-Q01  compile=PASS  tests=9/9  status=ACCEPTED
EXP04-Q02  compile=PASS  tests=8/8  status=ACCEPTED
EXP05-Q01  compile=PASS  tests=5/5  status=ACCEPTED
EXP05-Q02  compile=PASS  tests=5/5  status=ACCEPTED
EXP05-Q03  compile=PASS  tests=7/7  status=ACCEPTED
EXP06-Q01  compile=PASS  tests=4/4  status=ACCEPTED
EXP07-Q01  compile=PASS  tests=4/4  status=ACCEPTED
EXP08-Q01  compile=PASS  tests=5/5  status=ACCEPTED
EXP09-Q01  compile=PASS  tests=6/6  status=ACCEPTED
EXP10-Q01  compile=PASS  tests=4/4  status=ACCEPTED
EXP11-Q01  compile=PASS  tests=5/5  status=ACCEPTED
EXP12-Q01  compile=PASS  tests=5/5  status=ACCEPTED
Overall: 21 bundles, 21 accepted, 0 failed — PASS

$ make test
test_challenge  : 8/8 tests passed
test_compiler   : 9/9 tests passed
test_runner     : 7/7 tests passed
test_evaluator  : 8/8 tests passed
test_storage    : 5/5 tests passed
test_editor     : 5/5 tests passed
test_verifier   : 4/4 tests passed
test_app        : 4/4 tests passed
test_main       : 3/3 tests passed
Aggregate       : 53/53 unit tests passed (9/9 suites, 0 compiler warnings)
```

### 6.2 Live Terminal & Vim Application Screenshots (`docs/m7_screenshots/*.png`)

All screenshots below were captured directly from live X11 `xterm` sessions running `./build/labcheck` and `/usr/bin/vim` inside an isolated demo directory.

#### Figure 6.1: Startup Procedural ASCII Gate & Title Reveal (80x24)

![Figure 6.1 - Startup Procedural ASCII Gate & Title Reveal (80x24)](../m7_screenshots/01_startup.png)

*Shows the 14-frame deterministic character-density entrance (' .,:;+=*#%@'), glowing cyan LABCHECK wordmark, 'FE1VSEC1 // C PROGRAMMING ENVIRONMENT' subtitle, ambient particles, and non-blocking skip prompt.*

#### Figure 6.2: Initial Challenge Selection Screen & RPG HUD (80x24)

![Figure 6.2 - Initial Challenge Selection Screen & RPG HUD (80x24)](../m7_screenshots/02_challenge_list.png)

*Displays the 4-row RPG top HUD (SOLVED 0/21 segmented meter, MARKS 0.0/210, QUEST TARGET panel) and Experiment 01-05 syllabus rows rendered cleanly inside 80 columns.*

#### Figure 6.3: Challenge Detail Screen Separating Official Question & LabCheck I/O Contract

![Figure 6.3 - Challenge Detail Screen Separating Official Question & LabCheck I/O Contract](../m7_screenshots/03_challenge_details.png)

*Illustrates EXP04-Q02 ('Prime Number Check') with separate 'Official question' attribution (syllabus page 33 / LO3) and 'LabCheck task' automated contract.*

#### Figure 6.4: Live Foreground Vim Editing Session Launched Inside LabCheck

![Figure 6.4 - Live Foreground Vim Editing Session Launched Inside LabCheck](../m7_screenshots/04_vim_editor.png)

*Real /usr/bin/vim instance editing the persistent C11 solution for EXP04-Q02 (ChkPrime), displaying C syntax highlighting, line numbers, and ':w' confirmation after ncurses suspension.*

#### Figure 6.5: Accepted Evaluation Result Screen for EXP04-Q02 (8/8 Tests Passed)

![Figure 6.5 - Accepted Evaluation Result Screen for EXP04-Q02 (8/8 Tests Passed)](../m7_screenshots/05_accepted_result.png)

*Green [[ ACCEPTED ]] verdict badge, filled PASS (8/8) and SCORE (10.00/10) segmented meters, and per-test execution times in milliseconds.*

#### Figure 6.6: Compile Error Result & Bounded GCC Diagnostics (EXP01-Q01)

![Figure 6.6 - Compile Error Result & Bounded GCC Diagnostics (EXP01-Q01)](../m7_screenshots/06_compile_error.png)

*Red [[ COMPILE_ERROR ]] badge, 0/1 PASS and 0.00/10 SCORE meters, sanitized GCC diagnostic pointing to the missing semicolon before 'return', and zero-test execution notice.*

#### Figure 6.7: Failed Evaluation Result Showing Per-Test Mismatch Location (EXP04-Q01)

![Figure 6.7 - Failed Evaluation Result Showing Per-Test Mismatch Location (EXP04-Q01)](../m7_screenshots/10_wrong_answer.png)

*Red [[ FAILED ]] verdict reporting 0/9 tests passed with TEST_WRONG_ANSWER line and column mismatch diagnostics.*

#### Figure 6.8: Challenge List Reflecting Persisted Progress from attempts.tsv

![Figure 6.8 - Challenge List Reflecting Persisted Progress from attempts.tsv](../m7_screenshots/07_saved_progress.png)

*Top HUD updates live to SOLVED 1/21 and MARKS 10.0/210 while listing COMPILE_ERROR (red), FAILED (red), and [*] ACCEPTED (green 10.00/10) across attempted experiments.*

#### Figure 6.9: Experiment 12 File-Output Acceptance (stdout + encrypted.txt)

![Figure 6.9 - Experiment 12 File-Output Acceptance (stdout + encrypted.txt)](../m7_screenshots/11_exp12_file_output.png)

*EXP12-Q01 ('File Character Shift Cipher') passes 5/5 tests inside fresh isolated work/ directories, verifying both stdout messages and generated encrypted.txt byte-for-byte.*

#### Figure 6.10: Undersized Terminal Guard Triggered Below Minimum Dimensions (70x20)

![Figure 6.10 - Undersized Terminal Guard Triggered Below Minimum Dimensions (70x20)](../m7_screenshots/08_terminal_resize.png)

*Resizing the live X11 xterm window to 70x20 displays a non-crashing warning ('LabCheck - Terminal Too Small', minimum 80x24) rather than corrupting box layout.*

#### Figure 6.11: Responsive Expanded Terminal Layout After Window Resize (112x32)

![Figure 6.11 - Responsive Expanded Terminal Layout After Window Resize (112x32)](../m7_screenshots/09_terminal_resize_wide.png)

*Growing the same running session to 112x32 dynamically recalculates HUD meters, widens title columns (showing solved count 2/21 and 20.0/210 marks), and reveals Experiments 01-09 simultaneously.*

## 7. Conclusion

LabCheck successfully unifies Xavier Institute of Engineering's complete 12-experiment First-Year C Programming practical syllabus (`FE1VSEC1`) into an interactive, reliable, offline terminal practice system built in standard **C11**, **POSIX.1-2008**, **ncurses**, **GCC**, and **Vim**.

Through strict architectural layering, direct subprocess execution without `/bin/sh`, deterministic output and file comparators (`exact`, `norm_ws`, `float_tol`, and `stdout_files`), and a custom procedural ASCII startup + `80x24` RPG HUD, the project both aids first-year students during practical practice and serves as a concrete systems-programming showcase of pointers, structures, process control, and file persistence. All **53/53 unit tests across 9 test suites**, **0 compiler warnings**, and **21/21 official reference challenge bundles (112 test cases)** pass verification cleanly.

**Future Scope:** Optional multi-student classroom export summaries, instructor challenge authoring wizards for additional elective problems, and optional static analyzer integration (e.g., compiler warning categorization hints for beginners).

## 8. References.

### Academic & Course Materials (XIE `FE1VSEC1`)

1. Xavier Institute of Engineering (XIE), Mahim, Mumbai — *FY Autonomy Semester I Syllabus: C Programming for Problem Solving (`FE1VSEC1`)* (`sources materials/FY_Syllabus_Autonomy Sem-I_C_Programming.pdf`, pages 1–7, Official Experiments 1–12).

2. Xavier Institute of Engineering (XIE) — *C Programming Practical Experiments Compendium (`Experiments 4.1–12`)* (`sources materials/C_Programming_Experiments.pdf`).

3. Prof. Meena Ugale, Department of First Year Engineering, XIE — Course Lecture Decks: `1. Introduction to C Prog..pdf` (53 slides), `2. Control Structures.pdf` (32 slides), `3. Functions.pdf` (30 slides), `5. Arrays and Structure.pdf` (26 slides), and `6. Files.pdf` (16 slides).

4. Xavier Institute of Engineering (XIE) — *Mini-Project Report Contents Format* (`sources materials/Mini-project Report.docx.pdf`) and *Mini-project Evaluation Sheet for C Programming (`AY 2026-27`)* (`sources materials/Rubrics for Mini-project.docx.pdf`).

### Technical Standards & Systems References

5. ISO/IEC 9899:2011 — *Information technology — Programming languages — C (C11 Standard)*.

6. IEEE Std 1003.1-2008 (POSIX.1-2008) — System Interfaces Specification (`fork`, `execv`, `execvp`, `setpgid`, `kill`, `dup2`, `setrlimit`, `clock_gettime`, `ioctl TIOCGWINSZ`, `lstat`, `O_NOFOLLOW`).

7. GNU Compiler Collection (`gcc` 15.2.0) Manual & Standard Diagnostics Specification (`-std=c11 -Wall -Wextra -pedantic -fstack-protector-strong -lm`).

8. `ncurses` Programming Reference & Thomas E. Dickey — *Writing Programs with NCURSES* (`def_prog_mode`, `endwin`, `reset_prog_mode`, `resizeterm`, `clearok`, `KEY_RESIZE`).

9. Vim Reference Documentation (`/usr/bin/vim`) — POSIX command-line safety separator (`vim -- <path>`).
