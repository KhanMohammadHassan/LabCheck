# Final Academic Submission Checklist — LabCheck (FE1VSEC1)

**Project:** LabCheck: Local C Programming Practice and Automated Evaluation System  
**Institution:** Xavier Institute of Engineering (XIE), Mahim, Mumbai  
**Course:** C Programming for Problem Solving (`FE1VSEC1`), FY Engineering, Div `E`, Sem `I`, AY `2026–27`

---

## 1. Mandatory Team & Academic Placeholders (Fill Before Printing/PDF Export)

- [x] Official Institution, Course (`C Programming for Problem Solving`), Code (`FE1VSEC1`), AY (`2026–27`), Class (`First Year Engineering`), Division (`E`), and Semester (`I`) match XIE guidelines exactly.
- [x] Exact student roster verified with zero alterations:
  - `05` — **Khan Hassan**
  - `45` — **Jatin M. Kambli**
  - `27` — **Archit Sameer Mhatre**
  - `42` — **Mayank L. Jadhav**
- [ ] **Fill manually before submission:** Mini-project Group Number (currently marked `[To be filled]`).
- [ ] **Fill manually before submission:** Faculty Guide / Faculty Name (currently marked `[To be filled]`).
- [ ] **Fill manually before submission:** Date of Submission (currently marked `[To be filled]`).
- [ ] Attach/print the blank XIE **Mini-project Evaluation Sheet (20 Marks)** (`On-time Submission: 5`, `Program Logic Knowledge: 10`, `Demonstration: 5`) alongside the report cover/certificate page with scores left blank for the examiner.

---

## 2. Mandatory 8-Section Professor Report Format (`docs/submission/LabCheck_Mini_Project_Report.docx` & `.md`)

Verify exact heading titles and exact sequence matching `Mini-project Report.docx.pdf`:

- [x] Title/Cover Page, Group & Academic Metadata Table, Certificate/Rubric Summary, Table of Contents
- [x] `1. Aim / Objective`
- [x] `2. Requirements (Hardware and Software)`
- [x] `3. Introduction`
- [x] `4. Brief Description of the Project.` (includes architecture diagram, workflow state machine, 21-challenge table, execution-safety disclosure, and XIE `20` vs LabCheck `10` scoring boundary)
- [x] `5. Program Code` (verified verbatim C11 excerpts from all 10 `src/*.c` modules + cross-reference to [LabCheck_Source_Code_Appendix.md](LabCheck_Source_Code_Appendix.md))
- [x] `6. Output (with Screenshots)` (11 live PNG screenshots captured from `./build/labcheck` + real `/usr/bin/vim` in X11 `xterm`, plus CLI build/verifier/test proof)
- [x] `7. Conclusion`
- [x] `8. References.` (verbatim XIE syllabus/practical/lecture files + technical POSIX/C11/GCC/ncurses/Vim references)

---

## 3. Genuine Live Screenshots (`docs/m7_screenshots/*.png`)

All PNGs captured from genuine X11 `xterm` (`80x24`, `70x20`, `112x32`) running `./build/labcheck` and `/usr/bin/vim` in an isolated `/tmp/labcheck_demo` copy (`user_data/` in repository stays clean):

- [x] `01_startup.png` — Full startup ASCII architectural gate, `LABCHECK` wordmark & `FE1VSEC1 // C PROGRAMMING ENVIRONMENT` subtitle
- [x] `02_challenge_list.png` — Challenge selection HUD (`80x24`) showing loaded challenges and progress meters
- [x] `03_challenge_details.png` — Challenge Detail screen separating `Official question` and `LabCheck task` (`EXP04-Q02`)
- [x] `04_vim_editor.png` — Actual `/usr/bin/vim` session editing persistent `EXP04-Q02.c` file
- [x] `05_accepted_result.png` — `[[ ACCEPTED ]]` result screen (`8/8` tests, `10.00/10` score meter)
- [x] `06_compile_error.png` — `[[ COMPILE_ERROR ]]` result showing GCC missing-semicolon diagnostic
- [x] `07_saved_progress.png` — Saved progress HUD (`1/21` solved, `[*]`, persisted statuses across attempts)
- [x] `08_terminal_resize.png` — Minimum-size terminal guard (`70x20 < 80x24`)
- [x] `09_terminal_resize_wide.png` — Responsive expanded terminal layout (`112x32`)
- [x] `10_wrong_answer.png` — `[[ FAILED ]]` result showing per-test `TEST_WRONG_ANSWER` diff location
- [x] `11_exp12_file_output.png` — Experiment 12 (`EXP12-Q01`) `stdout + encrypted.txt` acceptance (`5/5`)
- [x] Original `.txt` terminal frame dumps (`01_startup_animation_frames.txt` .. `06_resize_70x20_and_110x32.txt`) preserved intact.

---

## 4. Engineering Freeze & Validation Evidence (Post-Package Integrity)

- [x] `src/`, `include/`, `Makefile`, `tests/`, `data/challenges/`, and [M7_COMPLETION_REPORT.md](../M7_COMPLETION_REPORT.md) are **unmodified** (engineering feature-freeze preserved); legacy drafts & intermediate milestone logs archived outside repository with SHA-256 manifest.
- [x] `user_data/` contains only `.gitkeep` (plus empty `build/` and `submissions/` runtime directories, zero leftover manual test attempts).
- [x] Concise module overview present at [docs/ARCHITECTURE.md](../ARCHITECTURE.md).
- [x] `make clean && make headers-check && make all && make verify-challenges && make test` completes cleanly with **0 compiler warnings** and **53/53 unit tests passed** (`9/9` suites).
- [x] `./build/verify_challenges` reports: `Overall: 21 bundles, 21 accepted, 0 failed — PASS` (`112/112` test cases).
- [x] [README.md](../../README.md) documents verified build commands, exact UI keybindings, challenge table, and honest execution-safety boundaries.

---

## 5. Document Layout, Viva Readiness & Archive Packaging

- [x] Every page of [LabCheck_Mini_Project_Report.docx](LabCheck_Mini_Project_Report.docx) converted via LibreOffice to PDF/PNG and visually audited for zero blank pages, crisp table borders, readable screenshots, and proper A4 margins/headers/page numbers.
- [x] [VIVA_PROGRAM_LOGIC_STUDY_SHEET.md](VIVA_PROGRAM_LOGIC_STUDY_SHEET.md) reviewed by all 4 team members (Parts A–F, `40` viva Q&As, 6 FE1VSEC1 syllabus module mappings, module logic sheet, and live demo script).
- [x] Local academic ZIP bundle (`docs/submission/LabCheck_Academic_Submission_Package.zip`, excluded from Git via `.gitignore`) generated for offline college handoff.
- [ ] Optional: Export `LabCheck_Mini_Project_Report.docx` to hardcopy/PDF after filling Group Number, Faculty Guide, and Submission Date.
