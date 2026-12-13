# Changelog

All notable changes to the LabCheck platform on `feat/web-platform` are documented here.

## [Unreleased] - 2026-12-12
### Added
- `docs/reports/2026-12-12_baseline_reconciliation.md`: Verified VM, Git, service, and C11 baseline (`53/53` unit tests, `21/21` bundles, `112/112` evaluation cases).
- `docs/ADR-001-product-architecture.md`: Scored comparison of Option A (`ttyd` + Vim) vs. Option B (browser-native workspace + C core + two-stage sandbox).
- `docs/PRODUCT_SPEC.md`: Complete functional and security specification for all student and admin workflows.
- `docs/DECISIONS.md` and `docs/PROJECT_STATUS.md`: Decision log and milestone tracking.
- `src/eval_worker_main.c` & `Makefile`: Added `build/labcheck_eval_worker` (`CORE_OBJS`, zero `ncurses`) with `sandbox-run`, `sandbox-batch`, and `grade-batch` Base64-safe JSON modes.
- `portal/`: Added Slice 1 FastAPI portal, SQLite WAL schema, Argon2id/CSRF auth, locally bundled CodeMirror 6 (`SHA256SUMS.txt`), workspace UI, and `pytest` parity/integration tests.
- `docs/reviews/M11_slice1_review_request.md` & `docs/reviews/REVIEW_AUTOMATION_BLOCKER.md`: Prepared Gate B review packet and recorded headless browser-review blocker.
- `execd/` (M13, 2026-12-13): `labcheck-execd` Unix-socket broker + `labcheck-sandbox:local` image (gVisor `runsc --platform=systrap`, release-20261207.4), systemd unit + deploy script + hostile-code suite (23/23 PASS); full 21/21 parity (112/112) through the sandbox.
- `src/process_runner.c` / `src/eval_worker_main.c`: opt-in `--run-as-uid/--run-as-gid` privilege drop (fail-closed), `RLIMIT_NPROC=32`, and /proc fork-bomb supervision for dropped-UID runs; local CLI behavior unchanged (53/53 tests still pass).
- `portal/`: `LABCHECK_EXEC_MODE=execd` socket client with shared Run/grade parsers + fake-socket test (pytest now 4/4). Production default remains `disabled`.
- `docs/reports/2026-12-13_m13_sandbox_gate_d.md`: Gate D evidence (benchmarks, hostile matrix, live bug log). Obsolete `labcheck-sessionctl` sudoers path retired on the VM (backup `/root/labcheck-retired-20261213/`).
