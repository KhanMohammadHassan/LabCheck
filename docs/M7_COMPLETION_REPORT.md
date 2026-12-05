# LabCheck M7 — Completion Report

**Milestone:** M7 — Visual Direction Upgrade (Cinematic ASCII Environment + RPG HUD)  
**Baseline:** M0–M6 approved; Phase 4 challenge bank (`21/21` bundles) approved  
**Execution Environment:** Ubuntu 26.04.1 LTS (`Linux labcheck 7.2.12-orbstack-00394-gbecdd6130068 aarch64 GNU/Linux`), `gcc (Ubuntu 15.2.0-16ubuntu1) 15.2.0`, `glibc 2.43`, `/usr/bin/vim`, core `ncurses` (`libncurses.so.6`)  
**Status:** Complete and verified (`53/53` automated tests passed, `0` compiler warnings, `21/21` challenge bundles accepted, `0` ASan/UBSan findings, live kernel PTY & interactive captures verified)

---

## 1. M7 Objectives & Implementation Summary

M7 transforms LabCheck's terminal presentation layer strictly inside [src/ui.c](../src/ui.c) without modifying public headers (`include/*.h`), backend logic (`src/challenge.c`, `src/compiler.c`, `src/process_runner.c`, `src/evaluator.c`, `src/storage.c`, `src/editor.c`, `src/app.c`, `src/main.c`, `src/verify_main.c`), build configuration ([Makefile](../Makefile)), or challenge data (`data/challenges/`).

In addition to all requested M7 visual deliverables, this milestone resolved the pre-M7 `52/53` `test_verifier` failure caused by manual session artifacts in [user_data](../user_data) (with explicit user approval and backup preservation) and generated live PTY terminal frame captures under [docs/m7_screenshots](m7_screenshots).

Key objectives achieved:
1. Added a 14-frame (`~630 ms`), non-blocking, keypress-skippable cinematic ASCII startup gate revealing the `LABCHECK` wordmark and `FE1VSEC1 // C PROGRAMMING ENVIRONMENT` subtitle.
2. Redesigned the Challenge List, Challenge Detail, Attempt Result, and Modal Notice views around framed RPG-style HUD panels with segmented progress/pass/score meters driven exclusively by real application metrics.
3. Fixed the `80x24` Challenge List right-edge horizontal clipping so every status field (`[*]`, ID, `Q` label, truncated title, best marks, and full latest attempt status) renders cleanly within 80 columns.
4. Added comprehensive UTF-8 to pure 7-bit ASCII sanitization before line wrapping so multi-byte dashes and compiler smart quotes no longer appear as ncurses `unctrl` (`~@~T`/`~@~X`/`~@~Y`) sequences.

---

## 2. Exact Files Changed & Cleanup Scope

### Production Source
- [src/ui.c](../src/ui.c) (modified): Sole production file modified for M7.
  - Added color palette indices (`PAIR_PASS`, `PAIR_ERR`, `PAIR_WARN`, `PAIR_ACCENT`, `PAIR_DIM`), `intro_played` flag in `struct UiContext`, and `chtype`-safe `ui_attr()` monochrome fallback helper.
  - Added UTF-8/ASCII sanitization helpers (`sanitize_segment_to_ascii()`, `sanitize_inline_ascii()`, `truncate_with_dots()`), `LineVec` kind tracking, and `push_section_banner()` / `apply_scroll_key()`.
  - Added `draw_segmented_meter()`, `draw_split_box_outline()`, updated `draw_header_and_footer()` with right-aligned semantic verdict/context badges, and added `draw_intro_frame()` / `play_startup_intro()`.
  - Refactored `ui_show_challenge_list()`, `ui_show_challenge_detail()`, `ui_show_attempt_result()`, `ui_show_message()`, and `ensure_min_terminal_size()` around framed RPG HUD headers and clean `80x24` clipping bounds.

### Test & Documentation Artifacts Added/Updated
- [tests/unit/test_verifier.c](../tests/unit/test_verifier.c) (approved maintenance update in `test_default_root_and_no_user_data_side_effect()`): Updated lines 541–608 so repo `user_data/attempts.tsv` side-effect checks inspect pre-existing presence/size/`st_mtim` before invoking the verifier rather than unconditionally failing when manual test history exists beforehand.
- [docs/M7_COMPLETION_REPORT.md](M7_COMPLETION_REPORT.md) (created): This completion report.
- [docs/m7_screenshots](m7_screenshots) (created): Captured 80x24 / 70x20 / 110x32 terminal frame archives from live PTY execution (`7` `.txt` files).

### Untouched Files Confirmed
- All 9 public headers under `include/`.
- All M1–M6 production C files (`challenge.c`, `compiler.c`, `process_runner.c`, `evaluator.c`, `storage.c`, `editor.c`, `app.c`, `main.c`, `verify_main.c`).
- [Makefile](../Makefile), `.gitignore`, all other test files under `tests/`, and all 21 official bundles under `data/challenges/`.

---

## 3. Startup Animation Design & Behaviour (`draw_intro_frame`, `play_startup_intro`)

- **Trigger & One-Time Lifecycle:** Executes at the start of `ui_show_challenge_list()` only after `ensure_min_terminal_size()` confirms `>= 80x24` and only when `!ui->intro_played` (never replays when returning to the list from detail/result screens, and never blocks startup error or empty-bank modals).
- **Deterministic Visual Choreography (`14` frames, `45 ms/frame` via `nanosleep()`, `~630 ms` max):**
  - Uses luminance-density ramp `" .,:;+=*#%@"` (`11` levels) with zero `rand()` calls.
  - **Frames 0–5:** Dark negative-space terminal gradually reveals twin sculpted stone monolith pillars (inward highlight falloff from sanctuary edge outward, tapered plinths, capitals), a curved vaulted portal archway overhead, sparse threshold ground mist with a deterministic traveling horizontal ripple wave (`r = rows - 5 .. rows - 2`, keeping `rows - 1` clean for the skip prompt), and sparse ambient spores in empty space (`mvinch(...) & A_CHARTEXT == ' '`).
  - **Frames 6–9:** Within the cleared sanctuary between pillars, the `5x47` ASCII `LABCHECK` wordmark crystallizes outward from ramp texture into bold `#` glyph blocks.
  - **Frames 10–13:** Reveals the exact subtitle `FE1VSEC1 // C PROGRAMMING ENVIRONMENT` cleanly below the wordmark (`sub_row = wm_top + wm_h + 2`) with a subtle horizontal rule and centered `"Press any key to enter environment..."` prompt on the bottom line.
- **Responsiveness & Safety:** Sets `nodelay(stdscr, TRUE)`, checks `getch()` both before and after each `nanosleep()` frame sleep, exits immediately if any non-`KEY_RESIZE` keypress arrives (consuming the skip key so e.g. `'q'` skips to the list rather than quitting), handles `KEY_RESIZE` dynamically (exiting early if resized below `80x24` so the size guard takes over), and unconditionally restores `nodelay(stdscr, FALSE)` before transitioning directly into the Challenge List.

---

## 4. RPG HUD & Screen-Design Changes

- **Persistent Top Header + Semantic Badges:** Every screen renders a compact `A_REVERSE | A_BOLD` top bar pairing context title on the left with a status/context badge on the right (`[FE1VSEC1 // 21 LABS]`, `[10 PTS]`, `[[ ACCEPTED ]]`, `[[ COMPILE_ERROR ]]`, `[[ FAILED ]]`, `[[ NOTICE ]]`, `[[ ERROR ]]`), plus a full-width dark inverted keyboard footer on `rows - 1`.
- **Framed Split HUD Panels (`draw_split_box_outline`) & Segmented Meters (`draw_segmented_meter`):**
  - **Challenge List:** `PROGRESS` (`SOLVED [|...:....:....:.....]  1/21`) and `QUEST TARGET` (`MARKS  10.0/210 | EXP04-Q02 Q4.2 [*]`), derived live from `challenges` and `progress`.
  - **Challenge Detail:** `SCORE & PROGRESS` (`BEST [||||||||||||||||||] 10.00/10`) and `SOURCE & LATEST` (`SRC: Saved | FAILED`), followed by scrollable `+--[ Official Question ]---+`, `+--[ LabCheck I/O Contract ]---+`, `+--[ Source & Provenance Note ]---+`, `+--[ Samples ]---+`, and `+--[ Vim Controls ]---+` sections.
  - **Attempt Result:** Dual meters `TEST PASS METER` (`PASS [...] p/t`) and `SCORE METER` (`SCORE [...] earned/max`), followed by sanitized Compiler Diagnostics and color-coded Per-Test breakdown rows.
  - **Modal Notices/Errors (`ui_show_message`):** Centered/framed `SYSTEM NOTICE` / `SYSTEM ERROR` ASCII dialog with sanitized wrapped body.
- **Monochrome & Restraint:** All `COLOR_PAIR(...)` attributes route through `ui_attr()` returning plain `A_BOLD` / `A_DIM` / `A_REVERSE` attributes when `ui->has_colors == false` (`TERM=vt100`). Zero Matrix rain, zero flashing, zero fake metrics/FPS, and zero non-ASCII box-drawing characters.

---

## 5. `80x24` Clipping Fix

Previously, list lines used `[%s] Q%-5s %-30.30s | Best: %5.2f/%-2d | Latest: %s%s` starting at column 1, exceeding `79` columns at `80x24` and clipping `Latest:` status off the right edge.

In `draw_challenge_list_row()`:
- Total line content is budgeted strictly to `inner_w = term_cols - 2` (`78` characters at `80` columns, preserving 1-column left/right margin).
- Fixed column widths: `> `/`  ` (`2`) + `[*] `/`[ ] ` (`4`) + `id` (`9`) + space (`1`) + `Q%-4.4s` (`5`) + space (`1`) + separator space (`1`) + `score_buf` (`| %5.2f/%-2d`, e.g. `10`) + `status_buf` (` | %-13.13s`, `16`) = `49` chars fixed -> leaving `title_w = 29` characters at `80` columns (`truncate_with_dots()` appends `..` when longer).
- Every required field (`[*]`, `EXPxx-Qyy`, `Q` number, truncated title, best score, and full `NOT_ATTEMPTED`/`COMPILE_ERROR`/`ACCEPTED`/`PARTIAL`/`FAILED` status) renders completely at `80x24`, while wider terminals (`110x32`) expand `title_w` automatically.

---

## 6. UTF-8 Sanitization Implementation

Before line wrapping, `line_vec_push_wrapped_kind()` and `sanitize_inline_ascii()` process every dynamic string (`challenge->title`, `problem_text`, `source_note`, sample inputs/outputs, compiler diagnostics, test details, and modal text) through `sanitize_segment_to_ascii()`:
- Decodes common multi-byte UTF-8 punctuation to pure ASCII equivalents:
  - Em-dash (`E2 80 94`) -> `--`
  - En-dash (`E2 80 93`) -> `-`
  - Curly single quotes (`E2 80 98`/`99`, emitted by GNU GCC diagnostics) -> `'`
  - Curly double quotes (`E2 80 9C`/`9D`) -> `"`
  - Bullet (`E2 80 A2`) -> `*`, Ellipsis (`E2 80 A6`) -> `...`
  - Right arrow (`E2 86 92`) -> `->`, comparisons `<=`/`>=`/`!=` (`E2 89 A4`/`A5`/`A0`), NBSP (`C2 A0`) -> space
- Expands `\t` to 4 spaces, drops non-printable ASCII control bytes (`< 0x20` and `0x7F`), and skips complete remaining 2/3/4-byte UTF-8 sequences cleanly as `?` before word-wrapping so multi-byte characters are never split across line wraps or printed as `~@~X` `unctrl` escapes.

---

## 7. Resolution of `52/53` `test_verifier` Failure

### Root Cause
1. [src/verify_main.c](../src/verify_main.c) never opens, reads, or modifies `user_data/`.
2. During the owner's `12:02` manual `./build/labcheck` launch inside the project workspace, LabCheck created genuine user-session state in `user_data/`:
   - `user_data/attempts.tsv` (`83` bytes): `2026-12-05T06:32:50Z\tEXP01-Q01\t1\tCOMPILE_ERROR\t0\t1\t0.00\t10\tsubmissions/EXP01-Q01.c`
   - `user_data/submissions/EXP01-Q01.c` (`53` bytes): user's test stub `#include<stdio> / void main{ printf("Hello World"); }`
   - `user_data/build/` (empty directory)
3. Line `589` of [tests/unit/test_verifier.c](../tests/unit/test_verifier.c#L589) previously failed unconditionally whenever `access("user_data/attempts.tsv", F_OK) == 0` existed prior to running `test_verifier`, producing `3/4` (`52/53` aggregate).

### Approved Resolution
- **Backup & Reset:** Backed up `attempts.tsv`, `submissions/EXP01-Q01.c`, and `build/` outside the repository and restored `user_data/` to `.gitkeep` only.
- **Test Hardening:** Updated `test_default_root_and_no_user_data_side_effect()` in [tests/unit/test_verifier.c](../tests/unit/test_verifier.c#L541-L608) to check `lstat("user_data/attempts.tsv", ...)` beforehand: asserting non-existence if initially absent, or unchanged `st_size` and nanosecond `st_mtim` if pre-existing, while keeping the isolated temporary empty-root test completely hermetic.

---

## 8. Build, Unit Test, Verifier, & Sanitizer Results (Final Verified Run)

### Standard Build & Validation (`make clean && make headers-check && make all && make verify-challenges && make test`)
- **`make headers-check`:** Exit `0`, **`0` warnings**.
- **`make all` & `make verify-challenges`:** Exit `0`, **`0` compiler warnings** across all `src/` (`ui.c` included), `tests/mocks/`, and `tests/unit/` targets under `-D_POSIX_C_SOURCE=200809L -std=c11 -Wall -Wextra -Wpedantic -Werror=implicit-function-declaration -O2`.
- **All 9 Unit Test Suites (`53/53 PASS`, Exit `0`):**

| Suite | Passed | Exit Code | Notes |
|---|---:|---:|---|
| `test-challenge` | `8/8` | `0` | Hermetic bundle & discovery validation |
| `test-compiler` | `9/9` | `0` | C11 flags, `-lm`, timeout pgroup cleanup |
| `test-runner` | `7/7` | `0` | Stdin/stdout/stderr, signals, limits |
| `test-evaluator` | `8/8` | `0` | Comparators, scoring, precedence |
| `test-storage` | `5/5` | `0` | Append-only TSV, best/latest, symlinks |
| `test-editor` | `5/5` | `0` | Vim lookup, argv, signals, mtime/inode |
| `test-verifier` | `4/4` | `0` | Includes hardened `user_data` side-effect test |
| `test-app` | `4/4` | `0` | App state machine + persistence workflows |
| `test-main` | `3/3` | `0` | CLI help/usage + non-TTY refusal guard |
| **Total (`make test`)** | **53/53** | **`0`** | **100% pass, `0` warnings** |

### Production Challenge Verifier (`./build/verify_challenges`)
- **Exit status:** `0`
- **Summary:** `Overall: 21 bundles, 21 accepted, 0 failed — PASS` (`EXP01-Q01` through `EXP12-Q01`).

### ASan + UBSan Results (`-O1 -g -fsanitize=address,undefined`)
- `test-app`: Exit `0`, `4/4` passed, `0` leaks or UBSan findings.
- `test-main` (including ASan-instrumented `./build/labcheck`): Exit `0`, `3/3` passed, `0` leaks or UBSan findings.
- `test-verifier` (after hardening edit): Exit `0`, `4/4` passed, `0` leaks or UBSan findings.
- Full ASan + UBSan instrumented `./build/labcheck` & `./build/test_editor --manual-tty` run via automated PTY harness: Exit `0`, **`0` memory leaks, ASan, or UBSan errors** across startup animation, keypress skip, `vt100` monochrome fallback, navigation, Vim edits/signals/resizes, evaluation verdicts, persistence, and clean exit (`make clean` + clean `-O2` rebuild re-verified afterward).

---

## 9. Live PTY Acceptance & Captured Terminal Frames

All interactive checks ran against the real compiled `./build/labcheck` and `./build/test_editor` binaries inside Linux kernel controlling PTYs (`pty.openpty()`, `setsid()`, `TIOCSCTTY`, `TIOCSWINSZ`/`SIGWINCH`, real `/usr/bin/vim`, real `gcc`) on an isolated copy of the 21 bundles:
- **M4 Real-Vim Smoke Test (`./build/test_editor --manual-tty`):** PASS (`kind=0 exit_code=0 term_signal=0 exists=1 non_empty=1 modified=1`, temp dir removed, `termios` restored).
- **M7 Intro Skip & Monochrome Check (`TERM=vt100`):** PASS (keypress mid-intro skipped immediately in `263 ms` without quitting; full HUD readable in monochrome mode).
- **M6/M7 16-Item Live Application TTY Acceptance:** **16/16 PASS** (80x24 launch, `70x20` resize guard & `80x24` restore redraw, all 12 experiments / 21 questions keyboard browsing, Detail HUD + UTF-8 `--` sanitization + no-source guard, Vim `:wq`/`:q`/`Ctrl+C` + `80x24 -> 110x32` resize inside Vim, `ACCEPTED` 8/8 `10.00/10`, `COMPILE_ERROR` sanitized `'main'` + retained `Best: 10.00`, `WRONG_ANSWER` & `RUNTIME_ERROR` `sig=6`, restart persistence, relative-path `attempts.tsv` with zero `INFRA_ERROR`, and restored `echo`/`icanon`/`isig`/alt-screen/cursor).

### Saved Frame Captures ([docs/m7_screenshots](m7_screenshots))
1. [01_startup_animation_frames.txt](m7_screenshots/01_startup_animation_frames.txt) — All 14 captured `80x24` startup frames (`t ~ 6 ms` through `t ~ 639 ms`).
2. [02_challenge_list_80x24.txt](m7_screenshots/02_challenge_list_80x24.txt) — Initial `80x24` Challenge Selection RPG HUD (`0/21` solved, unclipped `NOT_ATTEMPTED`).
3. [02b_challenge_list_solved_80x24.txt](m7_screenshots/02b_challenge_list_solved_80x24.txt) — Post-attempt `80x24` Challenge Selection RPG HUD (`1/21` solved `[*]`, `10.00/10 | FAILED` unclipped).
4. [03_challenge_detail_80x24.txt](m7_screenshots/03_challenge_detail_80x24.txt) — `80x24` Challenge Detail HUD (`EXP04-Q02`), scrolled sections (`--` em-dash sanitization, I/O contract, provenance, samples, Vim controls).
5. [04_attempt_accepted_80x24.txt](m7_screenshots/04_attempt_accepted_80x24.txt) — `80x24` Accepted Result HUD (`[[ ACCEPTED ]]`, dual `PASS`/`SCORE` meters, `Test 01..08: PASS`).
6. [05_attempt_compile_error_and_failed_80x24.txt](m7_screenshots/05_attempt_compile_error_and_failed_80x24.txt) — `80x24` Compile Error (ASCII-sanitized `'main'` / `'broken_syntax_token'`) and `FAILED` (`RUNTIME_ERROR` `sig=6`) Result HUDs.
7. [06_resize_70x20_and_110x32.txt](m7_screenshots/06_resize_70x20_and_110x32.txt) — Undersized `70x20` guard and expanded `110x32` Challenge List HUD.

---

## 10. Static Architecture & Boundary Checks

- **`ldd build/labcheck`:** Linked with `libncurses.so.6`, `libtinfo.so.6`, `libc.so.6`.
- **`ldd build/verify_challenges`:** Linked only with `libc.so.6` and `linux-vdso.so.1` (zero `libncurses` dependency).
- **`grep -rn "ncurses" src/ include/`:** Matched only `src/ui.c:4:#include <ncurses.h>`.
- **Forbidden-symbol scan** (`system|popen|gets|sprintf|strcpy|strcat|killpg|RLIMIT_NPROC` across `src/`, `include/`, `tests/unit/test_app.c`, `tests/unit/test_main.c`, `tests/mocks/`): Zero matches.

---

## 11. Known Limitations & Remaining Notes

- **Narrow ncurses ASCII normalization:** Unmapped multi-byte Unicode symbols beyond common typographic punctuation/arrows/comparisons map to `?` so narrow `ncurses` (`-lncurses`, no wide `ncursesw`) never leaks multi-byte `unctrl` control artifacts.
- **Detail Screen Metrics Summary:** Challenge Detail keeps the one-line textual `Marks / Saved Source / Best / Latest / Solved` summary directly beneath its `SCORE & PROGRESS` / `SOURCE & LATEST` HUD box for full scroll accessibility.
- **Root Refusal & Missing-Tool Startup Guards:** `test-main` verifies `--help`, invalid/excess CLI args, and non-TTY refusal; root refusal (`geteuid() == 0`) and missing-`vim`/missing-`gcc` startup exits remain verified by inspection (`src/main.c`) and unit modules (`test-editor`, `test-compiler`), while interactive aesthetics in a physical emulator were also confirmed visually by the owner inside `orb -m labcheck`.
