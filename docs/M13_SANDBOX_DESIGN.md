# M13 Execution Isolation & `labcheck-execd` Broker Design (Gate C)

**Date:** 2026-12-12  
**Status:** Implemented 2026-12-13 (Gate D evidence PASS; Gate C/D independent review still pending) — see Addendum §4 and `docs/reports/2026-12-13_m13_sandbox_gate_d.md`  
**Target VM:** `labcheck-server` (Ubuntu `26.04.1 LTS`, Linux `7.0.0-48-generic`, `x86-64`, Hyper-V)

---

## 1. Threat Model & Trust Boundaries
Student-submitted C11 programs compile to arbitrary native machine code.
- **Stage 1 (Untrusted Sandbox):** Compiles `solution.c` and runs the student binary against test `stdin` inside an ephemeral container (`--network none`, `--read-only`, `--cap-drop=ALL`, `--security-opt=no-new-privileges`, `--pids-limit=64`, `--memory=512m`, `--memory-swap=512m`, `--cpus=1`, `--ulimit core=0`). Never receives `reference.c`, `tests/*.out`, `tests/*.files`, or host secrets.
- **Stage 2 (Trusted Grader):** Runs outside the sandbox (`build/labcheck_eval_worker --mode grade-batch`) on bounded Base64 outputs/artifacts only. Never executes student code.

---

## 2. `labcheck-execd` Narrow Privileged Broker
- **Service:** `labcheck-execd.service` running as `root` (or dedicated `docker`-scoped account), **never** `labcheck-web`.
- **Socket:** `/run/labcheck-execd/execd.sock` (`RuntimeDirectory=labcheck-execd`, `RuntimeDirectoryMode=0750`, socket `0660 root:labcheck-web`).
- **Strict Protocol:** Accepts a single bounded JSON request (`<= 256 KiB`):
  - `mode`: `"run"` | `"evaluate"` (enum)
  - `challenge_id`: validated against canonical `data/challenges/` allowlist
  - `source_code`: UTF-8 string `<= 65,536` bytes
  - `stdin_text`: (for `mode="run"`) `<= 65,536` bytes
  - **Rejected:** arbitrary host paths, container names, shell fragments, `systemctl` arguments, or Docker flags.
- **Job Lifecycle:** Broker generates UUID `job_id`, stages `solution.c` (`0444`) and `inputs/` (`0444`) in a `0700` temp dir, runs `docker run --rm --runtime=runsc ... labcheck-sandbox:local`, captures bounded `stdout` JSON (`<= 8 MiB`), and removes the temp dir unconditionally in `finally`.

---

## 3. Hyper-V `gVisor/runsc` Verification Plan (Gate D)
1. Install `runsc` (`x86_64`) and configure `/etc/docker/daemon.json` with `"runtimes": {"runsc": {"path": "/usr/local/bin/runsc", "runtimeArgs": ["--platform=systrap"]}}`.
2. Benchmark 12-test batch + GCC compile latency against `LABCHECK_COMPILE_TIMEOUT_MS` (`5000 ms`).
3. Verify `RLIMIT_AS`, `RLIMIT_FSIZE`, `RLIMIT_CPU`, and `kill(-pgid, SIGKILL)` inside `runsc`.
4. Run hostile-code test matrix:
   - Infinite loop (`TLE`), memory bomb (`OOM`), `fork()` bomb (`--pids-limit=64`), output flood (`OLE`), symlink/FIFO `encrypted.txt` attack, `/etc/passwd` & `/var/run/docker.sock` probe, `socket()`/`connect()` network probe (`--network none`), `kill(-1, SIGKILL)` signal probe.
5. **Fallback Policy:** If `runsc --platform=systrap` fails or exceeds compile latency bounds on Hyper-V, document exact benchmark numbers and obtain independent reviewer + owner sign-off before any hardened `runc` + custom seccomp/AppArmor fallback.
