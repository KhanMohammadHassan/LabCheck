# Gate D2 Hardening — Evidence Report

**Date:** 2026-12-13 · **Reviews addressed:** Gemini BLOCK B1–B6/O1–O3,
ChatGPT Findings 1–8 (`docs/reviews/M13_gate_d_disposition.md`).
**Disposition of this sprint:** all D2 items implemented and verified below
except O1 (CAP_DAC_OVERRIDE narrowed — deferred, see §4) and B2's optional
seccomp fork-block (deferred, see §2). Portal execution remains **disabled**
pending re-review in both chats.

## 1. B1/F1 — Compiler isolation (Critical, reproduced pre-fix, fixed)

- GCC child now drops to dedicated **uid/gid 10002** (new `compiler` user in
  sandbox image): `setgroups(0)` → `setresgid` → `setresuid` → verify
  `getresuid/getresgid` all-equal → `PR_SET_NO_NEW_PRIVS` +
  `PR_CAP_AMBIENT_CLEAR_ALL` → `RLIMIT_NPROC=32`, `NOFILE=256`,
  `CPU=ceil(timeout)+1`, **`RLIMIT_AS=512 MiB`, `RLIMIT_FSIZE=64 MiB`**
  (added after `/dev/zero` OOM-killed the container, exit 137; with AS cap
  cc1 fails cleanly as compile error — verified at 256 MiB/512 MiB/1 GiB).
- Worker copies `solution.c` into compiler-owned `/work/compile` (0700,
  file 0400); compiler has **no path visibility into `/job`** (0700 root).
  Verified output binary is `lstat`-checked, moved to root-owned
  `/work/bin` (0755, file `0555 root:root`), compile dir deleted pre-tests.
- Evidence: `probes_gcc_status.sh` shim recorded the real GCC child:
  `Uid/Gid 10002×4, Groups empty, CapInh/Prm/Eff/Amb=0, CapBnd=0xe3
  (bounding only), NoNewPrivs=1, Seccomp=2`.
  Hostile: `#include "/job/inputs/02.in"` → Permission denied, secret
  absent from diagnostics; `.incbin` → compile fails; `/dev/zero` → clean
  compile error bounded (0.3 s). Note: `fchmod` must precede `fchown` in
  staging copy (non-owner chmod without CAP_FOWNER → EPERM, found live).

## 2. B2/F8 — Thread/setsid supervision & reap

- Supervisor now sums the **`Threads:`** field from `/proc/<pid>/status`
  (was TGID-only, blind to pthread bombs); poll 5 ms → **2 ms**.
- **Unconditional UID reap after every test** (all exit paths, before
  artifact capture): helper drops to 10001 and `kill(-1, SIGKILL)`, parent
  verifies zero 10001 tasks (counting threads) before the next test;
  failure = `infra_error` fail-closed. `--pids-limit` 256 → **512**.
- Evidence: setsid-survivor batch probe now `SURVIVOR_FREE` on all 8 tests
  (pre-fix: survivor seen in 7/8); thread bomb `timed_out` signal 9 with
  broker alive; concurrent burst (fork+infinite+thread+benign ×4) all
  contained, benign `sq=49` unaffected. Seccomp fork/clone block deferred:
  glibc may clone internally (malloc arenas); supervision+reap+NPROC
  contained every probe — revisit only if D2 re-review insists.

## 3. B4/B5/B6/F2/F3/F4/F6/F7 — Broker, parser, environment, resources

- **B5:** `/dev/shm:ro,noexec,nosuid,nodev,size=1m` (Docker default writable
  64 MiB shm was the verified stash channel); student+compiler env is now a
  5-entry **allowlist via execve/execvpe** (PATH/HOME/TMPDIR/LANG/LC_ALL) —
  probe: `env_count=5 env_dirty=0`, shm/tmp/work-top writes all FAIL,
  binary unlink/append FAIL (root-owned `/work/bin`).
- **B6:** strict JSON (duplicate-key + NaN/Infinity rejection), `type(v) is int`,
  NUL rejection, flat artifact regex, output cap **128 KiB**, authoritative
  `meta.cfg` limits/artifacts loaded by execd (client may only lower limits;
  artifacts must match exactly), per-connection cap 16, read timeout 5 s /
  write 10 s, exec-semaphore acquire timeout 30 s (schema fuzz + slow-loris
  tests pass; bool-int was already rejected pre-D2).
- **B4:** execd validates Stage-1 schema/types/Base64/decoded sizes in Python
  before forwarding; worker stdout capped at `8 MiB − 256 KiB` aligning with
  grade-batch's input cap; C parser depth guard (≤8, recursive skip) +
  trailing-data rejection. **ASAN+UBSan fuzz (`fuzz_grade_batch.py`): 12/12
  payloads clean** (deep nesting, truncation, bad escapes, NUL, huge ints,
  bad Base64, trailing garbage, dup keys, 9 MiB — exit 2 or clean
  `INFRA_ERROR`, zero sanitizer reports, no signals).
- **F2:** `probe_stage2_noexec.py` under `strace -f -e execve`: grade-batch
  spawns **exactly 1 execve (itself)** and still ACCEPTS EXP04-Q02 8/8.
- **F4:** `docker inspect` on a live sandbox container:
  `Memory=536870912 Swap=536870912 Pids=512 NanoCpus=1000000000` (swap cap
  equals memory cap — no extra GiB); tmpfs sizes+`nr_inodes` explicit.
- **F6:** FIFO artifact rejected pre-open (non-blocking, 0.3 s); existing
  lstat-walk + `O_NOFOLLOW` + `fstat` dev/ino capture retained (dirfd walk
  deferred — capture now runs only after the B2 reap, so no live student
  process can race the artifact path).

## 4. Deferred with rationale

- **O1 (remove CAP_DAC_OVERRIDE):** deferred. Worker still needs it to
  traverse/delete compiler- and student-owned dirs during staging cleanup
  and artifact capture; student/compiler processes hold zero caps
  regardless. Revisit via chown-back-to-root ordering if re-review requires.
- **B2 seccomp fork/clone block:** deferred (see §2).
- **C parser duplicate-key semantics:** last-wins, consistent across execd
  Python validation and C parser; broker now rejects duplicates on the
  socket path. Fuzz proves no crash either way.

## 5. Regression evidence (2026-12-13, this sprint)

- Host: `make test` **53/53**, `verify_challenges` **21/21 (112/112)**, portal pytest **4/4**.
- `execd/tests/test_execd_hostile.py`: **42/42 PASS** (23 original + 19 D2 cases incl. compiler leak/incbin/devzero, thread bomb, setsid reap, shm/env/binary, FIFO, schema fuzz ×7, slow-loris, concurrent burst, full cap-status probe).
- `execd/tests/parity_execd.py`: **21/21 ACCEPTED, 112/112, 6.4 s** through the hardened sandbox.
- Pre-fix probe `probes_b1_b2.py` rerun: B1 leak absent (`Permission denied`), setsid marker blocked at `/dev/shm` (ro), thread bomb timed-out, broker alive.
- Zero leftover containers/job dirs after every suite.

**Next:** re-review of this diff + evidence in both chats (Gate D2 exit
review). Execution remains disabled until that verdict lifts the BLOCK.
