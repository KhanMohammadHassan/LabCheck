# 1. Product and Project Context

## 1.1 What LabCheck is

LabCheck is a C programming practical trainer for first-year engineering students. The original application is a local C11/POSIX command-line application for the FE1VSEC1 practical syllabus.

The repository and project work to date describe:

- 12 practical experiments.
- 21 numbered challenges/sub-questions.
- 112 evaluation test cases.
- C11 compilation using GCC.
- A terminal UI built with ncurses.
- Vim as the existing editor.
- Automatic compilation and evaluation against expected outputs.
- Local attempt/progress persistence in `user_data/attempts.tsv`.
- Challenge content stored under `data/challenges`.
- User submissions/build artifacts stored under `user_data`.

Repository: https://github.com/KhanMohammadHassan/LabCheck

## 1.2 Product vision

Turn the validated practical engine into a reliable, browser-based learning environment that students can use without installing Linux, GCC, Vim, Docker, or any development tools on their personal devices.

The target is a complete student product, not just a public web terminal or static homepage.

### Target student journey

1. Student opens the LabCheck website on a laptop or desktop.
2. Student signs in using an approved account/invitation.
3. Student sees a simple dashboard showing the prescribed experiments, completion state, and progress.
4. Student opens an experiment and sees the professor's task wording, requirements, input/output expectations, and helpful instructions.
5. Student writes code in an in-browser editor with a clear starter template and accessible controls.
6. Student runs/compiles the program and sees understandable compiler errors or program output.
7. Student submits for evaluation and sees passed/failed test cases with actionable feedback that does not expose hidden expected answers unnecessarily.
8. Student's source code, attempts, results, and progress are saved to the correct account and are available after signing out or losing a session.
9. Student can resume work without having to understand Linux session management or terminal commands.

The workflow should be discoverable and forgiving. Avoid requiring students to know shell commands, terminal multiplexers, Docker, or Vim to complete ordinary tasks. Keep an optional terminal/advanced mode only if it offers real value and does not make the basic experience harder.

## 1.3 Product quality requirements

- Clear responsive UI, especially for ordinary laptop screens; mobile viewing may be supported, but code editing should remain practical on desktop.
- Strong visual hierarchy and concise language suitable for first-year students.
- One obvious primary action per screen.
- Helpful empty, loading, success, error, timeout, and disconnected states.
- Accessible keyboard navigation, focus states, readable contrast, and appropriately sized controls.
- No fake buttons or decorative controls that imply functionality.
- No confusing exposure of internal Docker ports, session IDs, Linux paths, or server errors to students.
- Save work frequently and make session interruptions recoverable.
- Explain compiler and test failures in student-friendly language while retaining raw diagnostic details for advanced inspection.
- Instructor/admin view for student access, activity, session health, and support.

## 1.4 Academic scope and correctness

The existing academic inventory is a controlled source of truth. A file named `LabCheck_Official_Challenge_Inventory_v0.1.md` was used to lock the challenge scope. It records 21 sub-questions across Experiments 1–12, a five-tier source-precedence policy, and a strict distinction between professor wording and LabCheck I/O contracts.

Antigravity must locate and read that inventory in the repository or the owner's files before modifying challenge content. Do not invent the names or order of its five precedence tiers from this handoff. If the file is not present, stop any content edits and report that the canonical inventory must be restored.

Rules:

- Preserve all 12 experiments and 21 challenges unless the owner explicitly approves a scope change.
- Preserve the professor's wording independently from the machine-readable I/O contract.
- Do not silently “correct” a professor-provided problem statement or alter expected inputs/outputs.
- Do not weaken, remove, or rewrite hidden tests just to make a submission pass.
- Keep challenge metadata, test cases, UI descriptions, and evaluation behavior consistent.
- Every change to challenge data requires regression testing of all 21 challenge bundles and all 112 test cases.

## 1.5 Existing technical foundation

The existing app is not a blank slate. It has a tested C11 engine and CLI. It should be treated as the trusted baseline whose behavior must remain stable while a better student-facing product is built around it.

Relevant existing components identified during prior work include:

- `src/compiler.c`
- `src/process_runner.c`
- `src/evaluator.c`
- `src/storage.c`
- `src/editor.c`
- `src/ui.c`
- `src/app.c`
- `src/main.c`
- `include/`
- `data/challenges/`
- `user_data/`

Confirm current paths and implementation before relying on this list.

## 1.6 Important product architecture decision

Do not automatically assume that exposing the existing ncurses/Vim application through ttyd is the final student experience. It was useful as an early browser-terminal proof of concept, but it still requires terminal and Vim knowledge.

Antigravity must evaluate two options and produce a short Architecture Decision Record (ADR):

**Option A: Browser portal plus existing terminal application.** Keep the C application as the student UI and expose it through isolated browser terminal sessions. Improve onboarding and session handling. This reuses more existing code but retains terminal-style interaction.

**Option B: Browser-native student application.** Build a proper web UI with challenge list, code editor, compile/run/submit controls, output and evaluation feedback. Reuse the existing challenge data and C evaluation/compiler core through a well-defined execution service or adapter. Keep the ncurses CLI as a regression-tested local interface.

Choose based on student usability, implementation risk, code reuse, security, reliability, and maintainability. The default product preference is the simplest experience for a student who is new to Linux and Vim. Do not undertake a wholesale rewrite without demonstrating why it is needed.

## 1.7 Stakeholders and working model

- **Owner:** Student project owner, product decisions and final acceptance.
- **Antigravity:** Primary implementation agent; inspect, code, run tests, integrate, document, and maintain the project.
- **ChatGPT:** Architecture and implementation guide, debugging support, reviewer, and handoff author.
- **Technical LLM:** Independent technical reviewer/auditor. Use it to scrutinize architecture, correctness, security, and test evidence rather than as an unverified authority.

Record disagreements between agents as explicit decisions with evidence. Do not let two LLMs silently overwrite each other's work.
