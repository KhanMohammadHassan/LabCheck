# Gate B Review Request — M11 Slice 1 & Headless C Worker

**Date:** 2026-12-12  
**Branch:** `feat/web-platform` (from `main` at `4647dc5`)  
**Reviewers:** ChatGPT (`Lab Check Monitization Future Modules`) & Gemini Technical LLM (`LabCheck Technicle LLM`)

---

## 1. Goal & Scope
Implement **ADR-001 Option B** Slice 1:
1. Thin headless C evaluation worker (`build/labcheck_eval_worker`) reusing `CORE_OBJS` (`challenge.o`, `compiler.o`, `process_runner.o`, `evaluator.o`) with zero `<ncurses.h>` dependency.
2. Strict two-stage execution/grading split (`sandbox-run` / `sandbox-batch` -> `grade-batch`) with Base64 byte-safe output capture.
3. Repo-managed FastAPI portal (`portal/`) with SQLite WAL persistence, invite-gated Argon2id auth, CSRF protection, locally bundled CodeMirror 6 (`SHA256SUMS.txt`), autosave w/ conflict detection, Run/Submit flow (`EXP01-Q01`, `EXP04-Q02`), beginner GCC hints, attempt history, and admin kill-switch.

---

## 2. Changed & Added Files
- `Makefile`: Added `EVAL_WORKER_SRCS`, `EVAL_WORKER_OBJS`, `EVAL_WORKER_BIN` (`build/labcheck_eval_worker`, linked only with `-lm`).
- `src/eval_worker_main.c`: New headless worker supporting `--mode sandbox-run`, `--mode sandbox-batch`, and `--mode grade-batch`.
- `.gitignore`: Ignores `portal/.venv/`, `__pycache__/`, `*.pyc`, `portal/data/*.db*`.
- `portal/requirements.txt`: Pinned FastAPI/Uvicorn/Jinja2/Argon2-cffi/pytest/httpx.
- `portal/app/`: `config.py`, `db.py`, `auth.py`, `challenges.py`, `worker_client.py`, `hints.py`, `cli.py`, `main.py`.
- `portal/app/static/`: `style.css`, `workspace.js`, `vendor/codemirror/{codemirror.bundle.mjs,lang-cpp.bundle.mjs,SHA256SUMS.txt}`.
- `portal/app/templates/`: `base.html`, `login.html`, `register.html`, `dashboard.html`, `workspace.html`, `help.html`, `admin.html`.
- `portal/tests/`: `test_eval_worker_parity.py`, `test_portal_slice1.py`.

---

## 3. Verification Evidence (Observed on `labcheck-server`)
- `ldd build/labcheck_eval_worker`: links only `libc.so.6` and `linux-vdso.so.1` (zero `libncurses`).
- `grep -rn "ncurses" src/ include/`: matches only `src/ui.c:4`.
- `make headers-check && make all && make verify-challenges && make test`: **53/53** C unit tests passed, **0** warnings.
- `./build/verify_challenges`: **21/21** bundles accepted, **112/112** test cases passed.
- `./portal/.venv/bin/pytest -v portal/tests/`: **3/3** passed:
  - `test_worker_parity_all_21_bundles`: **21/21** bundles (`112/112` tests) passed via two-stage `sandbox-batch` -> `grade-batch`.
  - `test_worker_nul_bytes_invalid_utf8_compile_error_tle_and_exp12_symlink`: verified lossless NUL (`\x00`) & invalid UTF-8 (`\xff`) Base64 capture, `300 ms` infinite-loop TLE, and `EXP12-Q01` symlink-to-`/etc/passwd` rejection (`not a regular file`).
  - `test_slice1_auth_csrf_isolation_and_eval_flow`: verified invite-only registration, single-use invite exhaustion, CSRF enforcement, non-leakage of `reference.c`/`tests/*.out`, `409` draft version conflict, GCC curly-quote hint extraction, `EXP04-Q02` `8/8` (`10/10`) submission, cross-user isolation (`403`), admin kill-switch (`503` on `/run`, `200` on `/draft`), logout revocation (`401`), and SQLite online backup.

---

## 4. Specific Gate B Questions for Reviewers
1. **Two-stage JSON/Base64 contract (`src/eval_worker_main.c`):** Any edge cases in `parse_stage1_json()` or Base64 decoding when handling oversized or malformed Stage 1 output?
2. **Thread/DB concurrency (`portal/app/db.py`):** `connect_db()` uses `check_same_thread=False` with `Uvicorn --workers 1` and `BEGIN IMMEDIATE` transactions so `async def` routes can share the `Depends(get_db)` connection across `await worker...` calls. Confirm whether per-operation connection scoping or `check_same_thread=False` is preferred before M14.
3. **Readiness for Gate C (M13 sandbox design):** Ready to proceed to `gVisor/runsc` + `labcheck-execd` broker design.
