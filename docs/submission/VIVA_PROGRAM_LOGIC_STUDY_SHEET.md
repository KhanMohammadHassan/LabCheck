# LabCheck — Viva & Program Logic Study Sheet (`FE1VSEC1`)

**Project:** LabCheck: Local C Programming Practice and Automated Evaluation System  
**Course:** C Programming for Problem Solving (`FE1VSEC1`) — XIE, First Year Engineering, Div `E`, Sem `I`, AY `2026–27`  
**Group Members:** Khan Hassan (`05`), Jatin M. Kambli (`45`), Archit Sameer Mhatre (`27`), Mayank L. Jadhav (`42`)  

> **How to use this sheet before the viva:** Read Part A cleanly until you can deliver the pitch without notes, review Part B to connect every syllabus chapter to both the 21 practice questions and our own C codebase, practise at least 10 Q&As from Part C + Part D per team member, and rehearse Part F's 4-minute terminal demo once on Linux.

---

## Part A: Plain-Language Project Pitch (20–30 Seconds)

> *"Our mini-project **LabCheck** is an offline C11 terminal application built using **ncurses**, **GCC**, and **Vim** for practising all 12 official practical experiments (21 questions) of our FE1VSEC1 C Programming syllabus. Instead of students switching manually between PDFs, compilers, and ad-hoc sample inputs, LabCheck displays the official syllabus question alongside a clearly separated input/output contract, launches Vim cleanly to write a persistent `.c` solution, compiles it under strict C11 warnings, runs each test case in an isolated temporary directory with timeout and resource guardrails, grades outputs and generated files out of 10 practice marks per problem, and records progress locally in a TSV history file."*

**Why is this different from a simple script or menu?**
1. It is written entirely in modular **C11** (`10` `.c` files and `9` `.h` headers, `8,743` total header/source lines) with zero Python/Node/web runtime dependencies.
2. It includes both an interactive terminal UI (`./build/labcheck`) and a completely separate headless verification executable (`./build/verify_challenges`) that proves all 21 reference programs pass all 112 tests (`21/21`).
3. Every engineering decision preserves academic integrity: syllabus mistakes or scenario wording remain verbatim under **Official Question**, while automated test assumptions live strictly under **LabCheck I/O Contract**.

---

## Part B: Mapping to All 6 FE1VSEC1 Syllabus Modules (`28` Hours)

This table shows both **(1) which practical experiments practise each syllabus module** and **(2) where LabCheck's own implementation uses that same C concept**.

| Module & Hours | Core `FE1VSEC1` Syllabus Topics | Practical Experiments Covered | Where Used Inside LabCheck's Own Source Code |
|---|---|---|---|
| **Module 1** *(4 hrs)* | Algorithms, flowcharts, C program structure, data types, variables, operators, precedence, `printf`/`scanf` | **Exp 1** (`Q1.1` Student Details, `Q1.2` Jogging Track Tiles) | `include/common.h` bounds/constants; `evaluator_compute_marks()` floating-point math (`src/evaluator.c`); arithmetic column sizing & meter ratio rounding (`((ratio * segs) + 0.5)` in `src/ui.c`). |
| **Module 2** *(5 hrs)* | `if`, `if-else`, nested `else-if`, `switch-case`, `for`, `while`, `do-while`, `break`, `continue` | **Exp 2** (`Q2.1` Eligibility, `Q2.2` Formula Table, `Q2.3` Matchstick Game, `Q2.4` Star Pattern), **Exp 3** (`Q3.1` Range, `Q3.2` Student Class `switch`, `Q3.3` Grace Marks `switch`) | `app_run()` main `while`/`switch` state machine (`src/app.c`); `attempt_status_pair()` / `test_status_pair()` `switch` statements (`src/ui.c`); `wait_child_with_timeout()` polling `for (;;)` loop (`src/process_runner.c`). |
| **Module 3** *(5 hrs)* | Function prototypes & definitions, arguments, parameter passing, recursion, strings & string handling | **Exp 4** (`Q4.1` Simplify Fractions, `Q4.2` Prime Check), **Exp 5** (`Q5.1` Digit Sum iter/rec, `Q5.2` Fibonacci, `Q5.3` Power), **Exp 8** (`Q8` Uppercase Form), **Exp 9** (`Q9` Sentence Analysis) | Clean `.h`/`.c` function prototypes across `include/*.h`; recursive directory cleanup (`cleanup_temp_tree()` in `src/verify_main.c` and `remove_tree_recursive()` in `src/process_runner.c` bounded by depth `<= 16`); safe ASCII sanitization and whitespace/CRLF string normalization (`src/ui.c`, `src/evaluator.c`). |
| **Module 4** *(6 hrs)* | 1D & 2D arrays, structures (`struct`), unions, nested structures, array of structures | **Exp 7** (`Q7` Matrix Operations on 2D arrays), **Exp 10** (`Q10` Student Merit List using `struct` array & sort) | Arrays of structs (`ChallengeList`, `AttemptResult.tests[32]`, `ProgressSummary.items[32]`); nested structs (`Challenge` embeds `ResourceLimits`, `ChallengeSample[]`, `ChallengeTestCase[]`); 2D static array `k_wordmark[5]` & particle table in `draw_intro_frame()` (`src/ui.c`). |
| **Module 5** *(4 hrs)* | Pointers, declaration, initialization, dereferencing, call by pointer, dynamic memory (`malloc`/`calloc`/`free`) | **Exp 6** (`Q6` Swap Call by Value vs Reference), **Exp 11** (`Q11` Multiple Results via Pointers) | Out-parameter pointers (`int *out_rows`, `size_t *out_len`, `AttemptResult *out_result`) returning multiple results; heap allocation with matching free helpers (`challenge_free()`, `attempt_result_free()`, `line_vec_free()`); opaque pointer `struct UiContext *ui` (`include/ui.h`). |
| **Module 6** *(4 hrs)* | File operations: opening, reading, writing, updating, closing (`fopen`, `fclose`, `fgets`) | **Exp 12** (`Q12` File Character Shift Cipher generating `encrypted.txt`) | Parsing `meta.cfg`, `problem.txt`, and `tests/NN.in/.out` (`src/challenge.c`); append-only `attempts.tsv` persistence (`storage_append_attempt()`, `storage_load_progress()` in `src/storage.c`); binary/byte file verification (`evaluate_declared_artifacts()` in `src/evaluator.c`). |

---

## Part C: 40 Probable Viva Questions & Model Answers

### Category 1: Project Fundamentals, Scope & Build System (`Q1`–`Q8`)

**Q1. What problem does LabCheck solve, and why did you choose C11 on Linux instead of Python or a web app?**  
LabCheck removes manual friction during C practical sessions by keeping the question specification, Vim editor, GCC compiler, deterministic test runner, and progress tracker in one offline terminal environment. Writing it in pure C11 with `ncurses` matches our `FE1VSEC1` syllabus directly—demonstrating pointers, structs, dynamic memory, and file I/O while avoiding any runtime dependency on Python, browsers, or internet access.

**Q2. What is `-std=c11` and `-D_POSIX_C_SOURCE=200809L` in your `Makefile`?**  
`-std=c11` tells GCC to enforce the ISO C 2011 standard (portable types like `bool`, clean declarations, no legacy K&R extensions). Standard C11 alone does not declare Linux system APIs like `fork()`, `waitpid()`, `clock_gettime()`, `fdopen()`, or `lstat()`, so `-D_POSIX_C_SOURCE=200809L` is passed in `CPPFLAGS` before any header is included to expose POSIX.1-2008 APIs cleanly.

**Q3. Why does `Makefile` compile with `-Wall -Wextra -Wpedantic -Werror=implicit-function-declaration -O2`?**  
Strict warning flags catch subtle bugs at compile time (unused variables, signed/unsigned comparisons, non-standard GCC extensions via `-Wpedantic`, and missing function prototypes via `-Werror=implicit-function-declaration`). All 9 C unit-test suites and both main binaries compile with zero warnings under these flags.

**Q4. Why are there TWO executables built by `Makefile` (`./build/labcheck` and `./build/verify_challenges`)?**  
`labcheck` (`src/main.c` + `app.c` + `ui.c` + `editor.c` + core modules) is the interactive terminal program linked with `-lncurses`. `verify_challenges` (`src/verify_main.c` + core modules ONLY) is a headless CLI verification tool that links neither `ui.o`, `app.o`, `editor.o`, nor `-lncurses`, allowing automated validation of all 21 official reference bundles (`112` tests) even without a terminal.

**Q5. Why does only `src/ui.c` include `<ncurses.h>`?**  
Keeping `<ncurses.h>` strictly inside `ui.c` gives clean modular architecture: business logic (`challenge.c`, `compiler.c`, `process_runner.c`, `evaluator.c`, `storage.c`, `app.c`) has zero coupling to terminal drawing and can be unit-tested independently using plain mocks (`tests/mocks/ui_stub.c`) without needing a live TTY.

**Q6. What is `make headers-check`, and why do you have it?**  
`headers-check` generates a temporary `.c` test file that `#include`s all 9 headers in `include/` and compiles it with strict warnings (`CFLAGS`). This proves every header is self-contained, has proper include guards (`#ifndef LABCHECK_..._H`), and has no missing type dependencies regardless of order.

**Q7. Why does `LabCheck` compile student solutions with `-std=c11 -Wall -Wextra -pedantic -O0 -g -fstack-protector-strong ... -lm`?**  
It compiles student submissions to the same C11 standard taught in lab, displays helpful warnings without hiding mistakes, disables heavy optimizations (`-O0 -g`) so diagnostics and runtime behavior are predictable for learners, adds stack buffer protection (`-fstack-protector-strong`), and appends `-lm` after the source path so `<math.h>` functions (`sqrt`, `pow`, `fabs`) link properly when used.

**Q8. Wait—do GCC compiler warnings fail a student's submission in LabCheck?**  
No. Unless compilation fails (non-zero GCC exit code, compilation timeout `5000 ms`, or missing binary), warnings are recorded in `has_warnings` and displayed under `[ Compiler Diagnostics ]`, while the test suite still executes. Compilation errors return `ATTEMPT_COMPILE_ERROR` with `0/N` tests executed and `0.00` marks.

---

### Category 2: Pointers, Memory Management & Structs (`Q9`–`Q15`)

**Q9. How does LabCheck use pointers to return multiple results cleanly from a function (Syllabus Module 5)?**  
Just like Experiment 11 (`EXP11-Q01`), functions in C can return an `int` status code (`0` for success, `-1` for error) while writing rich results into caller-provided struct or scalar pointers—such as `evaluator_evaluate_submission(..., AttemptResult *out_result)`, `challenge_load_all(..., ChallengeList *out_list, char *err_buf, ...)`, and `ensure_min_terminal_size(..., int *out_rows, int *out_cols)`.

**Q10. What is an opaque pointer (`UiContext *ui`), and why is it used in `include/ui.h`?**  
In `include/ui.h`, `typedef struct UiContext UiContext;` declares the struct name without exposing its fields (`initialized`, `has_colors`, `intro_played`) inside `ui.h`. Callers like `app.c` hold only a pointer (`UiContext *ui = ui_create();`) and cannot tamper with internal ncurses state—a clean C encapsulation technique.

**Q11. How do you prevent memory leaks when challenges, test results, and wrapped UI lines are allocated dynamically?**  
Every allocation (`malloc`/`calloc`/`realloc`) has a dedicated cleanup function: `challenge_free()` / `challenge_list_free()`, `compiler_result_free()`, `process_run_result_free()`, `attempt_result_free()`, and `line_vec_free()`. Functions also clean up partially allocated buffers on error paths before returning `-1`. *(Verified clean under AddressSanitizer/UndefinedBehaviorSanitizer in M7).*

**Q12. How do Challenge structures stay bounded in stack/memory usage without unbounded recursion or heap explosion?**  
`include/common.h` enforces explicit upper bounds: `LABCHECK_PATH_MAX` (`1024`), `LABCHECK_DIR_MAX` (`512`), `LABCHECK_REL_PATH_MAX` (`256`), `LABCHECK_MAX_CHALLENGES` (`32`), `LABCHECK_MAX_TESTS` (`32`), `LABCHECK_MAX_SAMPLES` (`8`), `LABCHECK_MAX_FILE_CHECKS` (`8`), `LABCHECK_TEXT_FILE_MAX` (`65536`), and `LABCHECK_DIAG_MAX` (`8192`).

**Q13. Why is directory buffer size `LABCHECK_DIR_MAX` (512) + `LABCHECK_REL_PATH_MAX` (256) smaller than `LABCHECK_PATH_MAX` (1024)?**  
So that safely joining `<base_dir> + "/" + <rel_path>` inside `join_path()` / `join_two_paths()` can never silently truncate a valid path, and any path exceeding the bound is cleanly rejected before a file operation (`snprintf` truncation checks!).

**Q14. How does `challenge_load_all()` sort challenges in Experiment 1..12 order instead of plain alphabetical order?**  
If `experiment_2` or `EXP10` were compared as raw strings, `"experiment_10"` could sort before `"experiment_2"`. `challenge_load_bundle()` extracts integer `experiment` and numeric `question` indices and sorts via `qsort()` using `compare_discovered_bundles()` (`src/challenge.c:929`) by numeric experiment number first, then question directory ordinal.

**Q15. Explain the difference between `lstat()` and `stat()` / why LabCheck checks `st_dev` and `st_ino` after `open(..., O_NOFOLLOW)`.**  
`stat()` follows symbolic links to their target, whereas `lstat()` inspects the link itself so we can reject symlinks cleanly (`S_ISLNK`). Opening with `O_NOFOLLOW` prevents following a symlink inserted between `lstat()` and `open()` (a classic TOCTOU race condition), and checking `fstat(fd)` matches `st_dev` and `st_ino` guarantees the opened descriptor refers to the exact regular file inspected.

---

### Category 3: POSIX Processes, Compiler, Runner & Vim Handoff (`Q16`–`Q26`)

**Q16. Why did you use `fork()` + `execv()` / `execvp()` instead of C's `system()` function?**  
**Advanced Concept — Concrete Project Trace:** `system("...")` passes a command string to `/bin/sh -c`, which creates shell-injection hazards if filenames contain spaces, quotes, or `;` / `$()`. LabCheck never invokes a shell:
- **In `src/compiler.c` (`compiler_compile`):** Passes an explicit `char *const argv[] = {"gcc", "-std=c11", ..., src_buf, "-o", out_buf, "-lm", NULL}` straight to `execvp("gcc", argv)`.
- **In `src/editor.c` (`editor_open_vim`):** Passes `{"vim", "--", src_buf, NULL}` (the `--` prevents a filename starting with `-` from being parsed as a Vim flag).
- **In `src/process_runner.c` (`process_runner_run`):** Executes the compiled binary by absolute path via `execv(bin_buf, argv)` (doesn't even search `PATH`).

**Q17. How do you redirect a student program's `stdin`, `stdout`, and `stderr` during automated testing?**  
After `fork()`, before calling `execv()`, the child process uses POSIX `dup2(stdin_fd, STDIN_FILENO)`, `dup2(stdout_fd, STDOUT_FILENO)`, and `dup2(stderr_fd, STDERR_FILENO)` (retrying if interrupted by `EINTR`). When the student's `printf()` writes to `fd 1` or `scanf()` reads from `fd 0`, the kernel automatically reads from `tests/NN.in` and writes into parent-owned `capture/stdout.txt` and `capture/stderr.txt`.

**Q18. Why are `capture/stdout.txt` and `capture/stderr.txt` placed in a separate directory outside `work/`?**  
Because `work/` is the child process's `chdir(work_dir)` working directory (used when challenges like `EXP12-Q01` create `encrypted.txt`). Keeping `capture/` in a parent sibling directory prevents a buggy student program from accidentally opening or overwriting the judge's captured output files by relative filename!

**Q19. What happens if a child's `execvp()` or `execv()` fails (e.g., binary missing)? How does the parent know?**  
**Advanced Concept — Concrete Project Trace:** LabCheck opens a `pipe(err_pipe)` marked `FD_CLOEXEC` with `fcntl()`. If `exec` succeeds, the kernel automatically closes `err_pipe[1]`, so the parent reading `err_pipe[0]` receives `0` bytes (EOF) and knows `exec` succeeded. If `exec` fails, the child writes `errno` into `err_pipe[1]` and exits via `_exit(126/127)`, allowing the parent to classify `INFRA_ERROR` cleanly rather than confusing it with a student program return code.

**Q20. Why does the child call `close_inherited_fds_except(err_pipe[1])` before `exec`?**  
So no open file descriptors (`>= 3`, such as open challenge files or terminal/log descriptors) leak from LabCheck into GCC, Vim, or a student binary (`LABCHECK_MAX_FD_CLOSE = 1024`), keeping execution clean and deterministic.

**Q21. How does LabCheck stop a student infinite loop or a slow `gcc` compilation cleanly?**  
Both `compiler_compile()` (`5,000 ms` timeout) and `process_runner_run()` (`1,000 ms` default timeout) place the child into its own **process group** (`setpgid(0, 0)` in child + `setpgid(pid, pid)` in parent to close scheduling races, tolerating `EACCES`/`ESRCH`). The parent polls `waitpid(pid, &status, WNOHANG)` in short `5 ms` intervals against `clock_gettime(CLOCK_MONOTONIC)`. Once the deadline passes, the parent terminates the **entire process group** with `kill(-pid, SIGKILL)` (never just the driver PID—vital for `gcc` which spawns `cc1`/`as`/`ld`!) and reaps the child.

**Q22. Why did you NOT set `RLIMIT_AS` (256 MiB address limit) on `gcc`, and why NOT `RLIMIT_NPROC` on student runs?**  
`gcc` (`cc1`/linker) can legitimately map >256 MiB of shared libraries/virtual memory on modern 64-bit Linux systems (`aarch64`/`x86_64`), which would trigger false compile failures if limited. `RLIMIT_NPROC` is per-UID across the entire OS user session—setting a low `RLIMIT_NPROC` in a child would interfere with other processes owned by the logged-in user (like the IDE or shell), so LabCheck intentionally omits it.

**Q23. How does `process_runner_run()` detect if a student program enters an infinite `printf` loop (`OUTPUT_LIMIT_EXCEEDED`)?**  
Before `execv()`, it calls `apply_rlimit(RLIMIT_FSIZE, output_limit_bytes + 1ULL)` (`65536 + 1` bytes). When captured `stdout.txt` or `stderr.txt` reaches `> 65536` bytes—or the process is killed by `SIGXFSZ` due to hitting `RLIMIT_FSIZE`—the runner classifies that test as `TEST_OUTPUT_LIMIT_EXCEEDED` instead of crashing or filling disk.

**Q24. Explain the exact Vim handoff sequence when the user presses `e`. How is it different from GCC/test child processes?**  
1. `editor_ensure_source_file()` creates/verifies persistent `.c` file (`O_CREAT | O_EXCL | O_NOFOLLOW`, `0600`) and captures pre-edit `stat` metadata.  
2. `ui_suspend_for_child()` saves `ncurses` mode (`def_prog_mode()`) and calls `endwin()` so the normal terminal returns.  
3. `editor_open_vim()` temporarily sets `SIGINT`/`SIGQUIT` to `SIG_IGN` in the parent (restored in child to `SIG_DFL`) and **explicitly keeps Vim in the same foreground process group** (NO `setpgid`!) so Vim retains terminal keyboard/TTY control.  
4. After `waitpid()` completes and signals are restored, `ui_resume_after_child()` runs `reset_prog_mode()`, queries `ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws)`, passes positive dimensions to `resizeterm(ws.ws_row, ws.ws_col)`, calls `clearok(curscr, TRUE)`, and redraws the UI.

**Q25. Why does `editor.c` NOT fall back to `nano` or `vi`, and why does it skip compiling an empty file after Vim closes?**  
Our SRS mandates Vim exclusively (`editor_check_vim_available()` verifies `vim` at startup). If a user opens Vim on a new file and exits with `:q!` without typing anything, `app.c`'s `is_nonempty_regular_file()` detects size `0` and notifies the user cleanly instead of passing a blank `.c` file to GCC.

**Q26. How does recursive cleanup of temporary test directories avoid dangerous shell commands (`rm -rf`)?**  
`remove_tree_recursive()` (`src/process_runner.c:508`) and `cleanup_temp_tree()` (`src/verify_main.c:63`) walk directories directly using `opendir()` / `readdir()`, inspect entries with `lstat()` (never following symlinks), enforce a strict depth limit (`LABCHECK_CLEANUP_MAX_DEPTH = 16`), `unlink()` files/symlinks, and `rmdir()` empty directories safely.

---

### Category 4: Evaluation, Comparators, Scoring & Storage (`Q27`–`Q34`)

**Q27. Walk through all three stdout comparators supported by LabCheck and when each is used.**  
1. **`exact` (`14` bundles):** Normalizes CRLF (`\r\n`) to LF (`\n`), then compares every byte identically (`COMP_EXACT`). Used where exact formatting/line endings matter (e.g., Star Pattern `EXP02-Q04`, Matchstick Game `EXP02-Q03`, Prime Check `EXP04-Q02`).  
2. **`norm_ws` (`4` bundles):** Normalizes CRLF to LF, trims leading/trailing spaces & tabs on each line, collapses internal horizontal whitespace runs to a single space, preserves line count/order, and strips only trailing empty lines (`COMP_NORM_WS`). Used on formatted tables/forms (`EXP01-Q01`, `EXP05-Q02`, `EXP07-Q01`, `EXP08-Q01`).  
3. **`float_tol` (`3` bundles):** Normalizes lines like `norm_ws`, splits each line into whitespace-delimited tokens, parses decimal numeric prefixes using `strtod()`, verifies identical non-numeric suffixes (so `"85.5%"` matches `"85.50%"` cleanly, while `"85.5 kg"` fails cleanly), and checks `fabs(expected - actual) <= float_tolerance` (`EXP01-Q02`, `EXP02-Q02`, `EXP10-Q01`).

**Q28. How does `compare_float_tol_line()` prevent edge cases like `"0x1.0p0"`, `"NaN"`, `"Inf"`, or overflow in `strtod()`?**  
Before calling `strtod()`, `parse_decimal_numeric_prefix()` checks the token does not begin with `0x` or `0X`, resets `errno = 0`, confirms at least one character was consumed, confirms `errno == 0`, and checks `isfinite(val)`! Thus hexadecimal floats, `NaN`, `Inf`, and range overflows are treated as plain strings rather than matching valid decimal numbers.

**Q29. Explain the difference between `TestStatus` and `AttemptStatus`, and how marks are calculated.**  
Each test case gets a `TestStatus`: `TEST_PASS`, `TEST_WRONG_ANSWER`, `TEST_RUNTIME_ERROR`, `TEST_TIME_LIMIT_EXCEEDED`, `TEST_OUTPUT_LIMIT_EXCEEDED`, `TEST_FILE_OUTPUT_MISMATCH`, or `TEST_INFRA_ERROR`.  
Across all `total_tests` in a challenge, `evaluator_rollup_status()` (`src/evaluator.c:657`) determines `AttemptStatus`:
- `ATTEMPT_INFRA_ERROR` if internal error occurred;
- `ATTEMPT_COMPILE_ERROR` if GCC failed (`0.00` marks);
- `ATTEMPT_ACCEPTED` if `passed_tests == total_tests` (`10.00` marks);
- `ATTEMPT_PARTIAL` if `0 < passed_tests < total_tests` (`marks * passed / total`);
- `ATTEMPT_FAILED` if `passed_tests == 0` (`0.00` marks).

**Q30. How does Experiment 12 (`File Character Shift Cipher`) verify `encrypted.txt` cleanly without polluting the repository?**  
Each test case executes inside a freshly created `<temp_root>/work/` directory. `reference.c` (or student code) writes `"encrypted.txt"` into its current directory (`work/`). After the child exits `0`, `process_runner_run()` captures declared `artifact_rel_paths` from `work/` cleanly, and `evaluate_declared_artifacts()` (`src/evaluator.c:691`) compares both length and bytes (`memcmp`) against `tests/NN.files/encrypted.txt` before `work/` is deleted.

**Q31. Explain how `attempts.tsv` stores progress cleanly and why infrastructure errors are NOT appended.**  
`storage_append_attempt()` (`src/storage.c:488`) uses `O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW` (`0600`) to write 9 tab-separated fields: `timestamp_utc` (via `gmtime_r` ISO-8601), `challenge_id`, `attempt_no`, `status`, `passed_tests`, `total_tests`, `earned_marks`, `max_marks`, and relative `source_path` (no absolute system directories). It rejects `ATTEMPT_INFRA_ERROR` so system/disk failures never penalize or corrupt a student's attempt history.

**Q32. What happens if `attempts.tsv` has a manually edited or corrupted line?**  
`storage_load_progress()` (`src/storage.c:713`) parses line-by-line within bounded buffer `LABCHECK_TSV_LINE_MAX` (`2048`). Any oversized or malformed line is safely skipped while incrementing `skipped_corrupt_lines` and setting a non-fatal warning—preserving all valid progress without crashing or overwriting history.

**Q33. Why do official syllabus problems like `EXP10-Q01` (`Student Merit List`) use distinct CET marks in tests?**  
The supplied syllabus Exchange/Selection sort in the course material is not stable when two records share identical CET marks. As locked in the LabCheck engineering specification, test inputs use strictly distinct CET marks so tie-ordering does not unfairly reject valid beginner sort implementations.

**Q34. What is the difference between LabCheck's `10` marks per challenge and XIE's `20`-mark Mini-Project Rubric?**  
Inside LabCheck, each of the 21 challenges awards `0–10` **automated practice marks** (`210` total across the bank) purely to help students measure coding accuracy. Separately, the XIE college evaluation sheet grades the entire student team out of **`20` marks**: `5` (On-time Submission) + `10` (Program Logic Knowledge) + `5` (Demonstration). The two scales are completely independent.

---

### Category 5: UI, Startup Animation, Unicode Sanitization & Edge Cases (`Q35`–`Q40`)

**Q35. How does the M7 startup animation render smoothly without locking the terminal or relying on `sleep()`?**  
`play_startup_intro()` (`src/ui.c:845`) uses `nodelay(stdscr, TRUE)` and steps through `14` deterministic frames spaced by `nanosleep` (`45 ms`, ~`630 ms` total) using luminance ramp `" .,:;+=*#%@"` (`draw_intro_frame()`). If the user presses any key other than `KEY_RESIZE`, it exits immediately into the Challenge List; if the terminal is resized below `80x24`, it yields directly to the resize guard.

**Q36. Why did you write `sanitize_segment_to_ascii()` in `src/ui.c`?**  
Problem files or GCC diagnostics can contain UTF-8 punctuation such as em-dashes (`—`), curly quotes, arrows (`->`), `<=`/`>=`/`!=`, bullets, or non-breaking spaces. Standard narrow `ncurses` (`mvaddnstr` without wide-char overhead) can garble multi-byte UTF-8 glyphs across column widths. `sanitize_segment_to_ascii()` (`src/ui.c:143`) maps common UTF-8 symbols cleanly to readable ASCII (`--`, `->`, `<=`, `'`, `"`, `*`) and skips/replaces unknown bytes cleanly before drawing or wrapping.

**Q37. How does LabCheck prevent horizontal clipping or text wrapping glitches on an exact `80x24` terminal?**  
Every row in the top 4-row RPG HUD (`LabCheck - ...`, `PROGRESS`/`QUEST TARGET`, `SOLVED`/`SCORE` meters) and list rows uses dynamic column calculation (`split_x = (term_cols / 2) - 1`, dynamic `title_w` with `truncate_with_dots()`, and `draw_clipped_line()` bounded by `term_cols - 1`). Even long titles fit cleanly inside `80` columns alongside the score (`| 10.00/10`) and status badge (`| ACCEPTED`).

**Q38. What happens if someone drags the terminal window smaller than `80x24` while LabCheck is open?**  
`getch()` receives `KEY_RESIZE`. `ensure_min_terminal_size()` (`src/ui.c:555`) immediately switches to a non-crashing guard screen (`"LabCheck - Terminal Too Small"`, reporting current vs required `80x24`) until the user either enlarges the terminal back to `>= 80x24` or presses `q` to quit safely.

**Q39. Why does `ui_resume_after_child()` NEVER call `resize_term(0, 0)` after Vim exits?**  
Passing `(0, 0)` to `resize_term()` in some environments fails to resync `ncurses` internal dimensions after a child program like Vim resized or cleared the terminal. Instead, LabCheck queries exact positive rows/columns via `ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws)` and calls `resizeterm(ws.ws_row, ws.ws_col)` + `clearok(curscr, TRUE)`, guaranteeing an instant clean redraw (`src/ui.c:958`).

**Q40. What startup safety checks execute in `main.c` before `app_run()` is ever entered?**  
In exact order (`src/main.c:1-73`):
1. Check `argc` / `--help` usage flag cleanly.  
2. Reject root execution (`if (geteuid() == 0)` -> print refusal to `stderr` and exit `1`).  
3. Check both `STDIN_FILENO` and `STDOUT_FILENO` are interactive TTYs (`isatty()`).  
4. Verify `"vim"` (`editor_check_vim_available()`) and `"gcc"` (`compiler_check_available()`) are executable via `PATH`.  
5. Initialize `user_data/`, `user_data/submissions/`, and `user_data/build/` (`storage_init_dirs()`).

---

## Part D: Tricky Follow-Up Questions ("How Did You Avoid Bugs / Handle Failures?")

| Potential Pitfall | How LabCheck Solves It (`src/*.c`) |
|---|---|
| **`setpgid()` race between parent and child** | Both child (`setpgid(0, 0)`) and parent (`setpgid(pid, pid)`) call `setpgid`; parent explicitly tolerates `EACCES`/`ESRCH` (`src/compiler.c:551`, `src/process_runner.c:813`). |
| **`kill(pid, SIGKILL)` leaves `cc1`/`ld` orphan subprocesses running** | Terminates the entire group using negative PID **`kill(-pid, SIGKILL)`** (`POSIX.1-2008`, avoiding non-POSIX `killpg()`). |
| **Output size overflow vs exact 65,536-byte output** | Sets `RLIMIT_FSIZE` to `output_limit_bytes + 1` so exactly `65,536` bytes still succeed while `>= 65,537` bytes or `SIGXFSZ` triggers `TEST_OUTPUT_LIMIT_EXCEEDED`. |
| **CRLF Windows line endings in test inputs/outputs** | All three comparators (`exact`, `norm_ws`, `float_tol`) run `normalize_crlf_alloc()` before comparing (`src/evaluator.c:67`). |
| **Student uses relative path `"../meta.cfg"` or symlink in bundle/artifacts** | `verify_bundle_subpath()` (`src/challenge.c`) and `is_safe_rel_path()` (`src/process_runner.c`) reject leading `/`, `.` or `..` segments, backslashes, and symlinks (`lstat`/`O_NOFOLLOW`). |
| **Educational cipher disclosure (`EXP12-Q01`)** | Explicitly labelled as a simple ASCII character-shift demonstration per syllabus—never represented as real cryptographic security. |
| **Unit-test verifier fails if manual test files are in `user_data/` or `data/challenges/`** | Fixed in Post-Phase-4 test patch: `test_verifier.c` creates its own hermetic `/tmp` test root containing an empty `data/challenges/` and `user_data/`, keeping repository data untouched. |

---

## Part E: Module-by-Module Quick Code Reference

| Module & File | Lines | Primary Responsibility | Key Functions & Symbols |
|---|---:|---|---|
| **Common** (`include/common.h`) | 108 | Fixed bounds, enums (`TestStatus`, `AttemptStatus`, `ComparatorType`), `ResourceLimits` | `LABCHECK_MIN_TERM_COLS=80`, `LABCHECK_MIN_TERM_ROWS=24`, `LABCHECK_MAX_TESTS=32` |
| **Entrypoint** (`src/main.c`) | 73 | CLI help, non-root check, TTY & Vim/GCC checks, dir init, launch app | `main()`, `geteuid()`, `isatty()`, `storage_init_dirs()`, `app_run()` |
| **Workflow** (`src/app.c`) | 369 | State machine (`LIST` ↔ `DETAIL` ↔ `RESULT` → `EXIT`), Vim edit & eval orchestration | `app_run()`, `handle_edit_action()`, `handle_evaluate_action()`, `is_nonempty_regular_file()` |
| **TUI** (`src/ui.c`) | 1,907 | Sole `<ncurses.h>` owner; startup intro, RPG HUDs, UTF-8 sanitizer, scroll/resize | `ui_create()`, `draw_intro_frame()`, `ui_show_challenge_list()`, `ui_show_challenge_detail()`, `ui_show_attempt_result()`, `ui_suspend_for_child()`, `ui_resume_after_child()` |
| **Editor** (`src/editor.c`) | 485 | POSIX Vim launcher + safe file initialization (`0600`), signal handoff | `editor_check_vim_available()`, `editor_ensure_source_file()`, `editor_open_vim()` |
| **Loader** (`src/challenge.c`) | 1,386 | Traversal-safe enumeration, strict `meta.cfg` key parsing, numeric sort | `challenge_load_bundle()`, `challenge_validate_bundle()`, `challenge_load_all()`, `challenge_list_free()` |
| **Compiler** (`src/compiler.c`) | 680 | Direct `execvp("gcc")`, `5s` group timeout, bounded stderr/stdout diagnostics | `compiler_check_available()`, `compiler_compile()`, `compiler_result_free()` |
| **Runner** (`src/process_runner.c`) | 947 | Fresh `capture/` + `work/` isolation, `execv`, `rlimits`, `5ms` polling, safe cleanup | `process_runner_run()`, `apply_rlimit()`, `wait_child_with_timeout()`, `remove_tree_recursive()` |
| **Evaluator** (`src/evaluator.c`) | 1,029 | Multi-test loop, 3 stdout comparators + declared file check, roll-up & marks | `evaluator_evaluate_submission()`, `evaluator_rollup_status()`, `evaluator_compute_marks()`, `compare_float_tol_line()` |
| **Persistence** (`src/storage.c`) | 873 | Append-only UTC TSV logger (`attempts.tsv`), resilient progress summary | `storage_init_dirs()`, `storage_append_attempt()`, `storage_load_progress()`, `storage_next_attempt_no()` |
| **Verifier** (`src/verify_main.c`) | 339 | Headless reference validator (`make verify-challenges`); zero UI linkage | `main()`, `cleanup_temp_tree()`, `print_failure_details()` |

---

## Part F: 3-to-5 Minute Live Demo Script (Exam Room Walkthrough)

**Before the examiner sits down (1 minute prep):**
1. Open terminal (`>= 80x24`, dark background recommended) inside the project root.
2. Verify build & tests cleanly:
   ```bash
   make test && ./build/verify_challenges
   ```
   *(Point out `53/53` tests and `Overall: 21 bundles, 21 accepted, 0 failed — PASS`.)*

**Minute 0:00–1:00 — Launch & Challenge Bank Overview:**
1. Run `./build/labcheck`. Point out the startup ASCII stone-gate entrance (`LABCHECK` + `FE1VSEC1 // C PROGRAMMING ENVIRONMENT`).
2. On the **Challenge List**, show the `PROGRESS` (`0/21`) and `MARKS` (`0.0/210`) HUD panels and scroll down using `j`/`k` or `PgDn` to show Experiments `01` through `12`.

**Minute 1:00–2:15 — Problem Contract + Live Vim Coding (`EXP04-Q02` Prime Number Check):**
1. Highlight `EXP04-Q02` (`Prime Number Check`) and press `Enter`.
2. Show the examiner how `Official Question` (syllabus prompt) is separated from `LabCheck I/O Contract` (clean `stdin`/`stdout` rule + resource limits) and `Samples`.
3. Press `e` to launch real **Vim** cleanly. Write (or fix) a small C11 `ChkPrime(int n)` solution, save and exit with `:wq` + `Enter`. Explain that `ncurses` suspended cleanly for Vim and automatically restored on return (`TIOCGWINSZ` + `resizeterm`).

**Minute 2:15–3:30 — Automated Compilation, Execution & Error Diagnostics:**
1. Press `r` inside LabCheck. Point out **`[[ ACCEPTED ]]`**, **`8/8` PASS meter**, **`10.00/10` SCORE meter**, and per-test execution times in milliseconds.
2. *(Fast error showcase — optional 30s)* Open `EXP01-Q01` (`e`), introduce a missing semicolon, `:wq`, press `r` -> show **`[[ COMPILE_ERROR ]]`** displaying exact GCC line diagnostics without running tests.
3. Press `l` to return to the Challenge List -> point out persisted **`[*]`**, **`10.00/10`**, updated `PROGRESS` meter (`1/21`), and `attempts.tsv` persistence.

**Minute 3:30–4:15 — Responsive Resize & Clean Exit:**
1. Briefly drag/shrink the terminal below `80x24` to demonstrate the `Terminal Too Small` safety guard, then expand above `80x24` to show instant live recovery.
2. Press `q` to exit cleanly and wrap up with any questions from the examiner!
