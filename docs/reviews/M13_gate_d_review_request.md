# Gate D Review Request — M13 Sandbox Implementation & Evidence

**Date:** 2026-12-13 · **Commit:** `b8d86a4` on `feat/web-platform` (local, not pushed)
**Hosts:** Ubuntu 26.04.1 VM `labcheck-server` (Hyper-V, 6 vCPU, 7.2 GiB RAM, kernel 7.0.0-48)
**Reviewers:** ChatGPT — product/architecture (`Lab Check Monitization Future Modules`);
Gemini Technical LLM — C/process/security (`LabCheck Technicle LLM`)
**Prior packets:** `docs/reviews/M11_slice1_review_request.md` (Gate B),
`docs/reviews/M13_gate_c_review_request.md` (Gate C design). This packet adds
Gate D implementation evidence. Owner directed M13-first at Checkpoint 0;
these reviews are the retrospective Gate B/C/D review before M14/M15.

## 1. Goal

Review the implemented ADR-001 Option B execution plane: browser-native
portal (Slice 1) + reused C11 evaluation core + two-stage ephemeral
sandbox, and judge whether it is safe to proceed to M14 (generalize/admin)
and M15 (deploy portal with `exec_mode=execd`, HTTPS/Cloudflare, invite
cohort). Portal production execution remains **disabled** until your
verdicts + owner sign-off.

## 2. What was built (commit b8d86a4, 67 files)

- `src/eval_worker_main.c` + Makefile `CORE_OBJS`: headless worker
  (`sandbox-run`, `sandbox-batch`, `grade-batch`), Base64-safe bounded JSON,
  links only libc (zero ncurses). Stage 1 compiles once, runs each test in a
  fresh work dir under `process_runner` rlimits; Stage 2 compares captured
  bytes vs hidden expected data outside the sandbox.
- Privilege drop (new in M13): worker runs as container-root, compiles, then
  drops each student process to uid/gid 10001 (`setgroups/setresgid/setresuid`,
  verified, fail-closed; `RLIMIT_NPROC=32`; sanitized env) before exec.
  Work dir chowned to the drop UID; capture dir stays root-only; stdin is
  inherited as fd 0 from root-opened `0600` files in a `0700` job dir.
- Fork-bomb supervision: wait loop counts dropped-UID tasks in `/proc`
  every 5 ms; >32 tasks → SIGKILL process group, reported as timeout.
- `execd/labcheck_execd.py`: root broker, Unix socket
  `/run/labcheck-execd/execd.sock` (0660 root:labcheck-web), strict JSON
  (unknown fields rejected; 64 KiB source/stdin; range-checked limits;
  canonical challenge allowlist; internally generated job/container names;
  semaphore 3; wall-clock cap; guaranteed cleanup; generic errors only).
  Deployed via systemd + `execd/deploy.sh`; image `labcheck-sandbox:local`
  (Ubuntu 24.04 + toolchain + worker only; no challenge data).
- Container flags: `--runtime=runsc --init --network none --read-only
  --cap-drop=ALL --cap-add=CAP_CHOWN,CAP_SETUID,CAP_SETGID,CAP_DAC_OVERRIDE,CAP_KILL
  --security-opt=no-new-privileges --pids-limit=256 --memory=512m --cpus=1
  --ulimit core=0,nofile=1024 --tmpfs /work:rw,exec,128m --tmpfs /tmp:0700,32m`,
  job dir bind-mounted read-only at `/job`.
- `portal/`: FastAPI + SQLite WAL, invite-gated Argon2id auth, CSRF,
  CodeMirror 6 vendored locally, autosave, Run/Submit, attempt history,
  admin kill-switch; `execd` socket client added (Stage 2 stays trusted-local).
- Obsolete ttyd path retired: `labcheck-web` sudoers wildcard +
  `labcheck-sessionctl` + session unit/launcher moved to
  `/root/labcheck-retired-20261213/` with manifest/rollback; verified
  `labcheck-web` can no longer sudo.

## 3. Evidence (observed live on labcheck-server, 2026-12-13)

- C regression: `make test` **53/53**, `verify_challenges` **21/21 bundles, 112/112**.
- Portal pytest **4/4** (incl. execd-client fake-socket test).
- Runtime: gVisor `runsc release-20261207.4`, `--platform=systrap`
  (`/dev/kvm` absent); tarball sha512 `f28c69c5…bf8` (65,737,842 B) verified.
- Benchmarks: hello-world runsc 245–252 ms vs runc 265–274 ms; GCC+run in
  container runsc 320–366 ms vs runc 326–330 ms (compile timeout 5,000 ms);
  all 21 challenges through execd: **21/21 ACCEPTED, 112/112, 6.5 s wall**.
- Hostile matrix via real socket (`execd/tests/test_execd_hostile.py`):
  **23/23 PASS** — protocol rejection ×3; valid run; uid=10001 + `CapEff=0`;
  infinite loop TLE; memory bomb OOM at 48 MiB (64 MiB cap); fork bomb
  contained (timeout-kill, broker survives); output flood bounded 65,536 B;
  disk flood SIGXFSZ; network `ENETUNREACH` (internet + docker bridge);
  no host `/etc/passwd` leak; no Docker socket / no `reference.c` in sandbox;
  `kill(-1)` ESRCH, `kill(1)` EPERM, worker alive; hidden inputs unreadable
  by path (all 8 tests); symlink `encrypted.txt` rejected non-regular;
  EXP04-Q02 ACCEPTED 8/8 Stage1(runsc)→Stage2; zero leftover containers/jobs.
- Live bugs found & fixed during Gate D (each reproduced on VM):
  image ENTRYPOINT argv shift (exit 2); Docker tmpfs `noexec` breaking
  `access(X_OK)` despite gcc exit 0; capless-root chown EPERM; capless-root
  chdir into student-owned dir EPERM; timeout `kill(-pgid)` EPERM without
  CAP_KILL (runs ended only via SIGXCPU as infra_error, on runc too);
  gVisor fork-bomb sentry death at pids wall instead of clean EAGAIN
  (probe-verified runsc vs runc) → NPROC + /proc supervision + pids 256.

## 4. Known limitations / residual risks (honest list)

- GCC compiles untrusted source as container-root holding
  CAP_CHOWN/SETUID/SETGID/KILL/DAC_OVERRIDE inside gVisor; student
  processes hold no caps. Compiler-escape → worker compromise is the
  residual boundary; gVisor is the mitigation, not elimination.
- Fork supervision polls every 5 ms with threshold 32 student tasks;
  a burst between polls is bounded by the wall timeout, SIGXCPU backup,
  pids-limit 256, and 512 MiB memory cap. Sentry death = infra_error
  (fail-closed, no marks recorded), mitigated but not impossible.
- Compile-once-per-batch in one container (fresh work dir per test,
  read-only rootfs, `/tmp` 0700 root, `/work` top-level root-owned):
  cross-test contamination was probed (hidden-input read, stash paths)
  but reviewers should challenge remaining channels.
- SQLite single-worker + portal/execd semaphores (3) are sized for one
  VM; 50+ concurrent readers/editors is still an unmeasured hypothesis.
- No public ingress yet; M15 (portal deploy to /opt, HTTPS, Cloudflare,
  backups/rollback) is not implemented.

## 5. Questions for reviewers

ChatGPT (product/architecture): Is the implemented slice faithful to
PRODUCT_SPEC/ADR-001? Any spec deviations that matter for students/admin?
Is the M14→M15 sequence and the evidence bar right? What must block release?

Technical LLM (security/C): Audit the two-stage boundary, worker JSON
contract (malformed/oversized Stage-1, Base64 edges), drop sequence
(setgroups→setresgid→setresuid→NPROC→env), /proc supervision races,
capability set, broker schema/allowlist, and hostile-matrix adequacy.
Is systrap acceptable long-term in Hyper-V? What additional hostile tests
or proofs do you require before public student execution?

Both: separate **blocking** issues from optional improvements; for each
finding give severity, evidence, impact, exact recommended fix, and a
verifying test. Conclude **APPROVE**, **APPROVE WITH CONDITIONS**, or
**BLOCK**, listing conditions. Do not assume unshown tests passed.
