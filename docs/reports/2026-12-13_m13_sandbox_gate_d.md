# M13 Sandbox Gate D — Evidence Report

**Date:** 2026-12-13 · **Branch:** `feat/web-platform` · **Host:** `labcheck-server`
**Direction:** Owner chose "M13 sandbox first" at Checkpoint 0. Independent
Gate B/C browser reviews remain pending (see `docs/reviews/REVIEW_AUTOMATION_BLOCKER.md`
update) and are still required before any public exposure; portal execution
stays **disabled** (live `/opt/labcheck-portal` skeleton untouched).

## 1. Runtime installed & verified (Hyper-V guest)

| Item | Observed |
|---|---|
| gVisor | `runsc version release-20261207.4`, OCI spec 1.2.1, installed from `gvisor.tar.zstd` (65,737,842 bytes, `sha512sum -c` OK: `f28c69c5312596b0fcb828158cb95476b58178b0062372f0c0ac3081bb2597316d2341ff2659fcc2c01f89c4d9dfde2e667ca8624af903c25f79fcb8bd2c4bf8`), extracted to `/usr/local/bin` (`runsc` + `gvisor-bin/`) |
| Platform | `--platform=systrap` pinned in `/etc/docker/daemon.json` (`runtimes.runsc.runtimeArgs`); `/dev/kvm` absent in this guest, so `kvm` platform is unavailable. Pre-systrap config backed up as `/etc/docker/daemon.json.bak-runsc-install` |
| Docker | 29.10.2; `hello-world` runs under both `runc` and `runsc` |
| Sandbox image | `labcheck-sandbox:local` (568 MB) — Ubuntu 24.04 + build-essential + `labcheck_eval_worker` built in-image; **no** challenge data, `reference.c`, expected outputs, ncurses or Vim. No `ENTRYPOINT` (broker passes argv explicitly — an entrypoint shifts argv[1] and breaks worker `--mode` parsing, found live) |

## 2. Benchmarks (runsc/systrap vs runc, this VM)

| Workload | runc | runsc (systrap) |
|---|---|---|
| `hello-world` container run (×3) | 265–274 ms | 245–252 ms |
| GCC compile + run trivial C11 in container (×3) | 326–330 ms | 320–366 ms |
| Worker compile step inside sandbox | — | 57 ms elapsed |
| Full evaluate job via execd (EXP04-Q02, 8 tests) | — | 0.32–0.37 s |
| All 21 challenges via execd (112 tests) | — | **21/21 ACCEPTED, 6.5 s total** (0.26–0.39 s/challenge) |

GCC overhead under systrap is negligible vs the 5,000 ms compile timeout.
No runc fallback is needed; none was taken.

## 3. Implementation (this milestone)

- `src/process_runner.c` / `include/process_runner.h`: opt-in privilege drop
  (`run_uid`/`run_gid`, default 0 = legacy local behavior, fail-closed when
  non-root requests a drop). Child: `setgroups` → `setresgid` → `setresuid`
  → verify → `RLIMIT_NPROC=32` → sanitized env, after rlimits, before exec.
  Work dir `chown`ed to the drop UID. Plus **fork-bomb supervision**: the
  wait loop counts the dropped UID's `/proc` tasks every 5 ms and SIGKILLs
  the process group past 32 tasks (reported as timeout).
- `src/eval_worker_main.c`: `--run-as-uid/--run-as-gid` for `sandbox-run`
  and `sandbox-batch`.
- `execd/labcheck_execd.py`: root broker on `/run/labcheck-execd/execd.sock`
  (`0660 root:labcheck-web`), strict JSON schema (unknown fields rejected),
  canonical challenge allowlist, 64 KiB source/stdin caps, range-checked
  limits, internally generated job/container names, ephemeral
  `--runtime=runsc --network none --read-only --cap-drop=ALL` +
  `CAP_CHOWN/CAP_SETUID/CAP_SETGID/CAP_DAC_OVERRIDE/CAP_KILL` (worker only;
  student process verified `CapEff=0`), `--tmpfs /work:rw,exec` (Docker tmpfs
  is noexec by default — live finding), `--pids-limit=256`, memory 512m,
  1 CPU, wall-clock cap, guaranteed container/job-dir cleanup, global
  semaphore 3. Stage 1 receives only `solution.c` + stdin test files
  (`0600 root` in `0700` dir); never `reference.c`/`tests/*.out`.
- `portal/`: `LABCHECK_EXEC_MODE=execd` client (socket transport; Stage 2
  `grade-batch` stays trusted-local). Defaults remain `disabled`.
- `execd/systemd/labcheck-execd.service` + `execd/deploy.sh` (deterministic
  image build + install to `/opt/labcheck-execd`).
- `execd/tests/test_execd_hostile.py`: 23-check hostile matrix (below).

### Live bugs found & fixed during Gate D (each reproduced on the VM)

1. Image `ENTRYPOINT` + explicit worker argv → worker exit 2. Fixed: no entrypoint.
2. Docker tmpfs `noexec` → `access(X_OK)` fails, `compiled_ok=false` despite gcc exit 0. Fixed: `exec` on `/work`.
3. `--cap-drop=ALL` → worker `chown` EPERM. Fixed: add back CAP_CHOWN/SETUID/SETGID.
4. Capless container-root `chdir` into student-owned work dir EPERM. Fixed: CAP_DAC_OVERRIDE (worker only).
5. Timeout `kill(-pgid)` EPERM without CAP_KILL → run only ended via SIGXCPU as `infra_error`. Fixed: CAP_KILL (worker only).
6. Fork bomb: gVisor does **not** fail `fork()` cleanly at pids exhaustion — sentry dies (`worker_exit=2`). Fixed: `RLIMIT_NPROC=32` + worker `/proc` supervision at 32 tasks + pids-limit 256 headroom. Verified: probe programs under runsc vs runc.

## 4. Hostile matrix — 23/23 PASS (`sudo python3 execd/tests/test_execd_hostile.py`)

Protocol rejection (unknown field / bad challenge / oversized source);
valid run; UID drop (`10001`) with `CapEff=0`; infinite loop (TLE);
memory bomb (OOM at 48 MiB under 64 MiB cap); fork bomb (contained,
timeout-killed, broker survives); output flood (bounded 65,536 B, SIGXFSZ);
disk flood (SIGXFSZ); network probes (`ENETUNREACH` to internet + Docker
bridge); host `/etc/passwd` leak absent; Docker socket + `reference.c`
absent in sandbox; `kill(-1)` ESRCH / `kill(1)` EPERM with worker alive;
hidden test inputs unreadable by path (8/8 tests); symlink `encrypted.txt`
rejected as non-regular; EXP04-Q02 reference ACCEPTED 8/8 via
Stage1(runsc)→Stage2(grade-batch); zero leftover containers/job-dirs.

Regression after worker changes: `make test` **53/53**, `verify_challenges`
**21/21 (112/112)**, portal pytest **4/4**, fail-closed drop check as
non-root (`infra_error=true`) all pass on the server.

## 5. Obsolete sessionctl path retired

`/etc/sudoers.d/labcheck-web-sessionctl` (`labcheck-web ALL=(root) NOPASSWD: …/labcheck-sessionctl *`),
`/usr/local/sbin/labcheck-sessionctl`, `labcheck-session@.service`, and
`labcheck-session-launcher` were moved (not deleted) to
`/root/labcheck-retired-20261213/` with `MANIFEST.txt` (hashes + prior
sudoers content). Verified after: `sudo -l -U labcheck-web` →
"not allowed to run sudo", `visudo -cf` OK, `labcheck-portal/nginx/docker/labcheck-execd`
all `active`, health endpoint OK, no ports 7681–7699. The empty
`/etc/nginx/labcheck-sessions/` include dir was left in place (inert).
Rollback: copy files back from the backup tree, `chmod 0440` the sudoers
file, `systemctl daemon-reload`.

## 6. Residual risks / before public exposure

- **Independent Gate B/C/D review still pending** (browser automation
  blocker). Do not expose publicly until reviewers examine this evidence
  and the owner signs off (M15).
- GCC runs as container-root with CAP_CHOWN/SETUID/SETGID/KILL/DAC_OVERRIDE
  under gVisor; student processes hold no caps. Re-benchmark `runsc`
  platform/perf on every gVisor/Docker upgrade.
- Portal production deployment (`portal/` → `/opt`, `LABCHECK_EXEC_MODE=execd`,
  `COOKIE_SECURE=true` behind HTTPS) is M15 work, not done here.
