# LabCheck Baseline Reconciliation & Verification Report

**Date:** 2026-12-12T15:59Z  
**Branch:** `feat/web-platform` (branched cleanly from `main` at `4647dc5`, preserving all untracked files)  
**Host:** `labcheck-server` (Microsoft Hyper-V Virtual Machine)

---

## 1. Host & Runtime Environment (Verified Live)

| Check | Observed Value |
|---|---|
| Hostname | `labcheck-server` |
| OS | Ubuntu `26.04.1 LTS` (`Linux 7.0.0-48-generic`, `x86-64`) |
| CPU | `6` vCPUs (`nproc`) |
| Memory | `7.2 GiB` total (`4.1 GiB` free, `6.4 GiB` available), `4.0 GiB` swap |
| Disk (`/`) | `28 GiB` LV (`ubuntu--vg-ubuntu--lv`), `9.4 GiB` used, `18 GiB` available (`36%`); `sda` is `60 GiB` |
| Non-Docker IP | `172.21.106.222` (`172.17.0.1` is Docker bridge) |
| Active Services | `labcheck-portal` (`active`), `nginx` (`active`), `docker` (`active`) |
| Listeners (`ss -ltn`) | `:22` (`0.0.0.0`/`[::]`), `:80` (`0.0.0.0`/`[::]`), `127.0.0.1:8000` (uvicorn), `127.0.0.53/54:53`, ephemeral loopback ports `35583`, `39157`; no listeners on `7681–7699` |
| Sysctl | `/etc/sysctl.d/99-labcheck-core-pattern.conf` -> `kernel.core_pattern=core` (`sysctl` confirmed) |
| Installed Packages / Tools | `python3` (`3.14.4` runtime / `3.14.3-0ubuntu2` pkg, `sqlite3` `3.46.1`, `python3-venv`), `nginx` (`1.28.3`), `ttyd` (`1.7.7`), `docker-ce` (`5:29.10.2`), `containerd.io` (`2.4.3`), `git` (`2.53.0`); `node`/`npm` not installed; `runsc` (`gvisor`) not installed; `/etc/docker/daemon.json` absent |

---

## 2. Discrepancies Found vs. Handoff Snapshot (`02_VERIFIED_CURRENT_STATE.md`)

1. **`/usr/local/sbin/labcheck-sessionctl` and `/etc/sudoers.d/labcheck-web-sessionctl` exist on disk:**
   - Handoff Sections `2.4` and `4.4` stated these files were drafted in chat and not confirmed installed.
   - Observed on VM:
     - `-rwxr-x--- 1 root root 3420 Dec 12 15:33 /usr/local/sbin/labcheck-sessionctl`
     - `-r--r----- 1 root root   72 Dec 12 15:33 /etc/sudoers.d/labcheck-web-sessionctl`
   - Because `labadmin` has `SUDO_NOPASSWD=no` (interactive sudo authentication required), these root-only files could not be read by Antigravity. **Security action required:** Owner should inspect both files (`sudo cat /etc/sudoers.d/labcheck-web-sessionctl /usr/local/sbin/labcheck-sessionctl`) to confirm whether an unsafe wildcard sudoers rule exists and remove/replace it before proceeding.
2. **Permission Boundaries for `labadmin`:**
   - `labadmin` groups: `labadmin adm cdrom sudo dip plugdev users lxd` (not in `docker`).
   - `/var/run/docker.sock` is `srw-rw---- root docker` (`permission denied` for `labadmin`).
   - `/opt/labcheck-portal` is `drwxr-x--- labcheck-web labcheck-web` (`Permission denied` for `labadmin`).
   - Privileged deployments, Docker tests, `runsc` evaluation, and `/opt/labcheck-portal` inspection/migration require either owner execution or a reviewed least-privilege deployment path.
3. **Missing Canonical Inventory Document:**
   - `LabCheck_Official_Challenge_Inventory_v0.1.md` (referenced in `01_PRODUCT_AND_PROJECT_CONTEXT.md` Section `1.4` and `05_DECISIONS_AND_OPEN_QUESTIONS.md` Section `5.4`) is **not present** in `/home/labadmin/LabCheck` or on the VM filesystem.
   - References to `LabCheck_Challenge_Inventory_Amendment_v0.2.1.md` and `LabCheck_Challenge_IO_Contracts_v0.1.1.md` also appear in `data/challenges/*/problem.txt` and `source_note.txt`, and those external markdown files are likewise absent from the repo.
   - Per Section `1.4`, zero edits were made to `data/challenges/`.
4. **Live Portal Verification:**
   - `curl -sS http://127.0.0.1/api/health` returned:
     `{"status":"ok","service":"LabCheck Portal","stage":"beta-prototype","experiments":12,"challenges":21,"evaluation_cases":112}`
   - `curl -sS http://127.0.0.1/` returned the prototype dark-theme HTML page.
   - `/etc/labcheck/sessions` and `/etc/nginx/labcheck-sessions` exist (`root:root`, empty).
   - `/usr/local/bin/labcheck-session-launcher` (`-rwxr-xr-x`, 778 bytes) and `/etc/systemd/system/labcheck-session@.service` and `/etc/systemd/system/labcheck-portal.service` match the handoff pack.

---

## 3. Repository & Working Tree State

- Upstream baseline: `main` at `4647dc5` (`feat: publish LabCheck C programming practice system`).
- Created working branch: `feat/web-platform`.
- Preserved pre-existing untracked files in working tree:
  - `.dockerignore` (9 lines)
  - `Dockerfile` (39 lines, `ubuntu:24.04` image for CLI container)
  - `labcheck_antigravity_handoff/` (`00_START_HERE.md` .. `05_DECISIONS_AND_OPEN_QUESTIONS.md`)
- `user_data/` contains only `.gitkeep` (clean).
- `data/challenges/` contains all `12` experiments (`experiment_01` .. `experiment_12`), `21` challenge bundles, `21` sample `.in`/`.out` pairs, and `112` evaluation test `.in`/`.out` cases (`EXP12-Q01` additionally includes `tests/01.files`..`05.files` for `encrypted.txt`).

---

## 4. Baseline C11 Build, Unit Tests & Challenge Verification

Executed inside `/home/labadmin/LabCheck`:

1. `make headers-check` — **PASS** (exit `0`, 0 warnings)
2. `make all` & `make verify-challenges` — **PASS** (exit `0`, binaries up to date)
3. `make test` — **PASS** (**53/53** across 9 unit suites):
   - `test_challenge`: `8/8` passed
   - `test_compiler`: `9/9` passed
   - `test_runner`: `7/7` passed
   - `test_evaluator`: `8/8` passed
   - `test_storage`: `5/5` passed
   - `test_editor`: `5/5` passed
   - `test_verifier`: `4/4` passed
   - `test_app`: `4/4` passed
   - `test_main`: `3/3` passed
4. `./build/verify_challenges` — **PASS**:
   - `Overall: 21 bundles, 21 accepted, 0 failed — PASS`
   - Confirmed `112/112` evaluation test cases passing across `EXP01-Q01` through `EXP12-Q01`.

---

## 5. C Core Reusability & Current Persistence Findings (Section 5.4)

- **Headless Evaluator API:** `src/challenge.c`, `src/compiler.c`, `src/process_runner.c`, and `src/evaluator.c` have **zero `<ncurses.h>` or TTY dependencies** (verified in `Makefile` `CORE_SRCS` / `VERIFY_SRCS` and `verify_main.c`).
  - `challenge_load_all()` loads and validates all 21 bundles in numeric order.
  - `evaluator_evaluate_submission()` compiles once via GCC (`5,000 ms` timeout) and runs every test case in an isolated `work/` + external `capture/` directory (`1,000 ms` default timeout, `setrlimit`, `exact`/`norm_ws`/`float_tol` comparators, `memcmp` artifact check).
  - `process_runner_run()` also accepts arbitrary `stdin_path` and `binary_path`, meaning custom-input "Run" and official "Submit" can both reuse the exact C core through a thin headless JSON worker binary.
  - However, `process_runner_run()` uses `setrlimit()` under the caller UID and explicitly notes it is **not** a kernel sandbox against hostile syscalls or `fork()` bombs (`RLIMIT_NPROC` is absent from `src/`). Execution of untrusted student code must therefore occur inside a strongly isolated sandbox/runtime.
- **Current Persistence (`src/storage.c`):**
  - Stores a single latest source file per challenge at `<user_data_dir>/submissions/<ID>.c` (`0600`) and compiled binary at `<user_data_dir>/build/<ID>`.
  - Appends 9-column tab-separated records (`UTC_ISO8601`, `challenge_id`, `attempt_no`, `status`, `passed_tests`, `total_tests`, `earned_marks`, `max_marks`, `source_rel_path`) to `<user_data_dir>/attempts.tsv`.
  - Limitations for a multi-user web platform: no schema versioning, no user/student ID, no per-attempt source snapshot (later edits overwrite `<ID>.c`), and no persisted compiler diagnostics or per-test failure details.
