#!/usr/bin/env python3
"""labcheck-execd — narrow privileged execution broker (M13, ADR-001 Option B).

Trust boundary
--------------
* This process runs as root and is the ONLY component allowed to talk to
  Docker. The web portal (labcheck-web) talks to it over a Unix socket
  (``0660 root:labcheck-web``) with a strict, bounded JSON protocol.
* Clients may not supply host paths, container names, shell fragments,
  Docker flags, or systemd actions. Job IDs, staging directories, and
  container names are generated here.
* Stage 1 (untrusted) runs inside a single ephemeral sandbox container
  per job: ``--runtime=runsc`` (gVisor, systrap), ``--network none``,
  read-only rootfs, capabilities dropped except CAP_CHOWN/CAP_SETUID/
  CAP_SETGID/CAP_KILL/CAP_DAC_OVERRIDE for the worker (student processes
  end with none), no-new-privileges, PID /
  memory / CPU limits, tmpfs work area. The container receives ONLY the
  student's ``solution.c`` and test stdin files (as ``0600 root`` files
  under a ``0700`` directory). It never receives ``reference.c`` or any
  expected-output (``tests/*.out`` / ``tests/*.files``) material.
* ``labcheck_eval_worker`` runs as root inside the container, compiles
  once, then drops each student process to UID/GID 10001
  (``--run-as-uid``) before exec, so student code cannot read other
  tests' stdin files by path, signal the worker, or stash state across
  tests (fresh owned work dir per test, read-only rootfs, destroyed
  container per job).
* Stage 2 (trusted grading) never happens here: this broker returns the
  bounded Base64 Stage-1 JSON and the portal's trusted ``grade-batch``
  compares it against hidden expected data outside the sandbox.

Protocol: one JSON request per connection (client half-closes write side),
one JSON response line. See execd/README.md.
"""

from __future__ import annotations

import grp
import json
import os
import re
import shutil
import socket
import socketserver
import subprocess
import sys
import tempfile
import threading
import time
import uuid
from pathlib import Path

# --------------------------------------------------------------------------
# Operator configuration (environment only; never client-controlled)
# --------------------------------------------------------------------------

SOCKET_PATH = os.getenv("LABCHECK_EXECD_SOCK", "/run/labcheck-execd/execd.sock")
EXEC_ROOT = Path(os.getenv("LABCHECK_EXEC_ROOT", "/run/labcheck-jobs"))
CHALLENGES_DIR = Path(
    os.getenv("LABCHECK_CHALLENGES_DIR", "/home/labadmin/LabCheck/data/challenges")
)
SANDBOX_IMAGE = os.getenv("LABCHECK_SANDBOX_IMAGE", "labcheck-sandbox:local")
SANDBOX_RUNTIME = os.getenv("LABCHECK_SANDBOX_RUNTIME", "runsc")
WORKER_BIN = "/usr/local/bin/labcheck_eval_worker"
RUN_AS_UID = 10001
RUN_AS_GID = 10001
DOCKER_BIN = os.getenv("LABCHECK_DOCKER_BIN", "/usr/bin/docker")

MAX_REQUEST_BYTES = 262144          # 256 KiB hard request cap (design doc)
MAX_RESPONSE_BYTES = 16 * 1024 * 1024
MAX_SOURCE_BYTES = 65536            # 64 KiB
MAX_STDIN_BYTES = 65536             # 64 KiB
MAX_CONCURRENT = max(1, min(8, int(os.getenv("LABCHECK_MAX_CONCURRENT_EXEC", "3"))))
MAX_WALL_SECONDS = int(os.getenv("LABCHECK_MAX_JOB_WALL_SECONDS", "60"))
SOCKET_TIMEOUT_SECONDS = 60

_CHALLENGE_ID_RE = re.compile(r"^EXP(0[1-9]|1[0-2])-Q[0-9]{2}$")
_IMAGE_RE = re.compile(r"^[a-z0-9][a-z0-9._-]*(:[A-Za-z0-9][A-Za-z0-9._-]*)?$")
_ARTIFACT_RE = re.compile(r"^[A-Za-z0-9_][A-Za-z0-9_.-]*(/[A-Za-z0-9_][A-Za-z0-9_.-]*)*$")

_semaphore = threading.BoundedSemaphore(MAX_CONCURRENT)


def log(message: str) -> None:
    print(f"labcheck-execd[{os.getpid()}]: {message}", file=sys.stderr, flush=True)


# --------------------------------------------------------------------------
# Canonical challenge allowlist (built from the trusted challenges tree)
# --------------------------------------------------------------------------

def build_allowlist(challenges_dir: Path) -> dict[str, Path]:
    """Map canonical challenge ID -> tests/ directory, from on-disk bundles."""
    allowlist: dict[str, Path] = {}
    if not challenges_dir.is_dir():
        raise RuntimeError(f"challenges dir missing: {challenges_dir}")
    for meta_path in sorted(challenges_dir.glob("experiment_*/Q*/meta.cfg")):
        bundle = meta_path.parent
        m = re.fullmatch(r"experiment_(\d{2})", bundle.parent.name)
        q = re.fullmatch(r"Q(\d{2})", bundle.name)
        if not m or not q:
            continue
        cid = f"EXP{m.group(1)}-Q{q.group(1)}"
        # Cross-check the bundle's own declared id; refuse mismatches.
        declared = None
        for line in meta_path.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.strip().startswith("id="):
                declared = line.strip().split("=", 1)[1].strip()
                break
        if declared != cid:
            raise RuntimeError(f"challenge id mismatch in {bundle}: {declared!r} != {cid!r}")
        tests_dir = bundle / "tests"
        if tests_dir.is_dir():
            allowlist[cid] = tests_dir
    if not allowlist:
        raise RuntimeError("no challenge bundles found for allowlist")
    return allowlist


ALLOWLIST: dict[str, Path] = {}


# --------------------------------------------------------------------------
# Request validation (strict schema; unknown fields rejected)
# --------------------------------------------------------------------------

class BadRequest(ValueError):
    pass


def _require_int(req: dict, key: str, lo: int, hi: int) -> int:
    v = req.get(key)
    if isinstance(v, bool) or not isinstance(v, int) or not (lo <= v <= hi):
        raise BadRequest(f"invalid {key}")
    return v


def validate_request(req: object) -> dict:
    if not isinstance(req, dict):
        raise BadRequest("request must be a JSON object")
    mode = req.get("mode")
    if mode not in ("run", "evaluate"):
        raise BadRequest("invalid mode")

    allowed = {
        "mode", "challenge_id", "source_code",
        "timeout_ms", "memory_mb", "output_limit_bytes", "max_open_fds",
        "artifacts",
    }
    if mode == "run":
        allowed.add("stdin_text")
    unknown = set(req.keys()) - allowed
    if unknown:
        raise BadRequest("unknown request fields")
    missing = allowed - set(req.keys())
    if missing:
        raise BadRequest("missing request fields")

    cid = req["challenge_id"]
    if not isinstance(cid, str) or not _CHALLENGE_ID_RE.match(cid) or cid not in ALLOWLIST:
        raise BadRequest("invalid challenge_id")

    source = req["source_code"]
    if not isinstance(source, str) or len(source.encode("utf-8")) > MAX_SOURCE_BYTES:
        raise BadRequest("invalid source_code")

    artifacts = req["artifacts"]
    if not isinstance(artifacts, list) or len(artifacts) > 4:
        raise BadRequest("invalid artifacts")
    for a in artifacts:
        if (
            not isinstance(a, str)
            or not _ARTIFACT_RE.match(a)
            or ".." in a.split("/")
        ):
            raise BadRequest("invalid artifacts")

    out = {
        "mode": mode,
        "challenge_id": cid,
        "source_code": source,
        "timeout_ms": _require_int(req, "timeout_ms", 100, 5000),
        "memory_mb": _require_int(req, "memory_mb", 32, 512),
        "output_limit_bytes": _require_int(req, "output_limit_bytes", 1024, 1048576),
        "max_open_fds": _require_int(req, "max_open_fds", 16, 256),
        "artifacts": list(artifacts),
    }
    if mode == "run":
        stdin_text = req["stdin_text"]
        if not isinstance(stdin_text, str) or len(stdin_text.encode("utf-8")) > MAX_STDIN_BYTES:
            raise BadRequest("invalid stdin_text")
        out["stdin_text"] = stdin_text
    return out


# --------------------------------------------------------------------------
# Job staging + sandbox execution
# --------------------------------------------------------------------------

def _write_file(path: Path, data: bytes, mode: int) -> None:
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, mode)
    try:
        os.write(fd, data)
    finally:
        os.close(fd)
    os.chmod(path, mode)


def stage_job(req: dict) -> tuple[Path, list[str], int]:
    """Create the 0700 job dir; return (job_dir, worker_argv, test_count)."""
    job_dir = Path(os.fsdecode(tempfile.mkdtemp(dir=str(EXEC_ROOT), prefix="job_")))
    try:
        os.chmod(job_dir, 0o700)
        _write_file(job_dir / "solution.c", req["source_code"].encode("utf-8"), 0o444)

        header = (
            f"{req['timeout_ms']} {req['memory_mb']} {req['output_limit_bytes']} "
            f"{req['max_open_fds']} {len(req['artifacts'])}"
        )
        common_worker_args = [
            "--source", "/job/solution.c",
            "--binary", "/work/solution.bin",
            "--work-root", "/work",
            "--run-as-uid", str(RUN_AS_UID),
            "--run-as-gid", str(RUN_AS_GID),
        ]

        if req["mode"] == "run":
            _write_file(job_dir / "stdin.txt", req["stdin_text"].encode("utf-8"), 0o600)
            argv = common_worker_args + [
                "--stdin", "/job/stdin.txt",
                "--timeout-ms", str(req["timeout_ms"]),
                "--mem-mb", str(req["memory_mb"]),
                "--output-limit", str(req["output_limit_bytes"]),
                "--max-fds", str(req["max_open_fds"]),
            ]
            for a in req["artifacts"]:
                argv += ["--artifact", a]
            return job_dir, ["--mode", "sandbox-run", *argv], 1

        # evaluate: stage trusted test inputs only (never .out/.files).
        tests_dir = ALLOWLIST[req["challenge_id"]]
        in_files = sorted(tests_dir.glob("*.in"))
        if not (1 <= len(in_files) <= 32):
            raise BadRequest("challenge has no staged test inputs")
        inputs_dir = job_dir / "inputs"
        os.mkdir(inputs_dir, 0o700)
        container_inputs: list[str] = []
        for idx, src in enumerate(in_files, start=1):
            if src.is_symlink() or not src.is_file():
                raise BadRequest("challenge test input is not a regular file")
            data = src.read_bytes()
            if len(data) > MAX_STDIN_BYTES:
                raise BadRequest("challenge test input too large")
            name = f"{idx:02d}.in"
            _write_file(inputs_dir / name, data, 0o600)
            container_inputs.append(f"/job/inputs/{name}")
        manifest = "\n".join([header, *req["artifacts"], *container_inputs]) + "\n"
        _write_file(job_dir / "manifest.txt", manifest.encode("utf-8"), 0o444)
        return job_dir, ["--mode", "sandbox-batch", *common_worker_args,
                          "--manifest", "/job/manifest.txt"], len(in_files)
    except BaseException:
        shutil.rmtree(job_dir, ignore_errors=True)
        raise


def docker_argv(job_dir: Path, container_name: str, worker_argv: list[str]) -> list[str]:
    return [
        DOCKER_BIN, "run", "--rm", "--init",
        f"--runtime={SANDBOX_RUNTIME}",
        "--network", "none",
        "--read-only",
        "--cap-drop=ALL",
        # The worker starts as container-root only so it can chown each
        # test work dir and setresuid/setresgid the student process to
        # 10001. Those caps are required for that, plus CAP_DAC_OVERRIDE:
        # with --cap-drop=ALL the container-root worker is treated as an
        # ordinary user for other-owned directories (it cannot chdir into
        # the student-owned work dir, read student artifacts, or clean up
        # — all verified live). CAP_KILL is likewise required: the worker
        # must SIGKILL the timeout process group after the student has
        # dropped to uid 10001 (without it kill(-pgid) fails EPERM and
        # the run only ends via RLIMIT_CPU — verified live on runc+runsc).
        # Every other capability stays dropped, and the dropped student
        # process holds no capabilities at all (setresuid away from root
        # clears permitted/effective sets).
        "--cap-add=CAP_CHOWN",
        "--cap-add=CAP_SETUID",
        "--cap-add=CAP_SETGID",
        "--cap-add=CAP_DAC_OVERRIDE",
        "--cap-add=CAP_KILL",
        "--security-opt=no-new-privileges",
        # Headroom for sentry/gofer host threads; actual student-task
        # bounding is done by the worker's /proc supervision + wall
        # timeout (gVisor does not fail fork() cleanly at this wall).
        "--pids-limit=256",
        "--memory=512m",
        "--memory-swap=512m",
        "--cpus=1",
        "--ulimit", "core=0",
        "--ulimit", "nofile=1024",
        # NOTE: docker tmpfs mounts are noexec by default; the compiled
        # student binary must be executable from /work, so opt in explicitly.
        "--tmpfs", "/work:rw,exec,size=128m,mode=0755",
        "--tmpfs", "/tmp:rw,size=32m,mode=0700",
        "--mount", f"type=bind,src={job_dir},dst=/job,readonly",
        "--name", container_name,
        SANDBOX_IMAGE,
        WORKER_BIN,
        *worker_argv,
    ]


def execute_job(req: dict) -> dict:
    job_id = uuid.uuid4().hex
    container_name = f"labcheck-job-{job_id[:16]}"
    job_dir: Path | None = None
    started = time.monotonic()
    try:
        job_dir, worker_argv, test_count = stage_job(req)
        wall = min(
            MAX_WALL_SECONDS,
            int(15 + (req["timeout_ms"] / 1000.0) * test_count + 10),
        )
        argv = docker_argv(job_dir, container_name, worker_argv)
        try:
            proc = subprocess.run(
                argv,
                capture_output=True,
                timeout=wall,
                env={"PATH": "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"},
            )
        except subprocess.TimeoutExpired:
            subprocess.run(
                [DOCKER_BIN, "rm", "-f", container_name],
                capture_output=True, timeout=15,
            )
            return {"ok": False, "job_id": job_id, "error": "execution timed out"}
        if proc.returncode != 0:
            log(f"job={job_id} worker_exit={proc.returncode} stderr_len={len(proc.stderr)}")
            return {"ok": False, "job_id": job_id, "error": "execution worker failed"}
        if len(proc.stdout) > MAX_RESPONSE_BYTES:
            return {"ok": False, "job_id": job_id, "error": "execution output too large"}
        try:
            worker_json = json.loads(proc.stdout.decode("utf-8"))
        except (ValueError, UnicodeDecodeError):
            return {"ok": False, "job_id": job_id, "error": "execution worker failed"}
        key = "run" if req["mode"] == "run" else "stage1"
        return {"ok": True, "job_id": job_id, key: worker_json}
    finally:
        if job_dir is not None:
            shutil.rmtree(job_dir, ignore_errors=True)
        # Belt-and-braces: --rm should already have removed it.
        subprocess.run(
            [DOCKER_BIN, "rm", "-f", container_name],
            capture_output=True, timeout=15,
        )
        log(
            f"job={job_id} mode={req['mode']} challenge={req['challenge_id']} "
            f"elapsed={time.monotonic() - started:.2f}s cleaned"
        )


# --------------------------------------------------------------------------
# Unix-socket server
# --------------------------------------------------------------------------

class JobHandler(socketserver.StreamRequestHandler):
    def handle(self) -> None:
        self.request.settimeout(SOCKET_TIMEOUT_SECONDS)
        try:
            chunks: list[bytes] = []
            total = 0
            while True:
                chunk = self.rfile.read(65536)
                if not chunk:
                    break
                total += len(chunk)
                if total > MAX_REQUEST_BYTES:
                    self._respond({"ok": False, "error": "request too large"})
                    return
                chunks.append(chunk)
            try:
                req = validate_request(json.loads(b"".join(chunks).decode("utf-8")))
            except (ValueError, UnicodeDecodeError):
                self._respond({"ok": False, "error": "invalid request"})
                return

            if not _semaphore.acquire(timeout=MAX_WALL_SECONDS + 30):
                self._respond({"ok": False, "error": "execution queue busy"})
                return
            try:
                result = execute_job(req)
            except BadRequest:
                result = {"ok": False, "error": "invalid request"}
            except Exception:  # never leak host internals to the client
                log("internal error during job execution (details suppressed)")
                result = {"ok": False, "error": "execution worker failed"}
            finally:
                _semaphore.release()
            self._respond(result)
        except (OSError, TimeoutError):
            return

    def _respond(self, payload: dict) -> None:
        data = (json.dumps(payload, separators=(",", ":")) + "\n").encode("utf-8")
        if len(data) <= MAX_RESPONSE_BYTES:
            self.wfile.write(data)
            self.wfile.flush()


class ThreadedUnixServer(socketserver.ThreadingMixIn, socketserver.UnixStreamServer):
    daemon_threads = True
    allow_reuse_address = True


def main() -> int:
    global ALLOWLIST
    if not _IMAGE_RE.match(SANDBOX_IMAGE):
        log(f"refusing invalid sandbox image name: {SANDBOX_IMAGE!r}")
        return 2
    ALLOWLIST = build_allowlist(CHALLENGES_DIR)
    EXEC_ROOT.mkdir(parents=True, exist_ok=True)
    os.chmod(EXEC_ROOT, 0o700)

    sock_path = Path(SOCKET_PATH)
    sock_path.parent.mkdir(parents=True, exist_ok=True)
    if sock_path.exists() or sock_path.is_symlink():
        sock_path.unlink()

    old_umask = os.umask(0o007)
    try:
        server = ThreadedUnixServer(SOCKET_PATH, JobHandler)
    finally:
        os.umask(old_umask)
    # Socket must be exactly root:labcheck-web 0660 (design doc §2).
    web_gid = grp.getgrnam("labcheck-web").gr_gid
    os.chown(SOCKET_PATH, 0, web_gid)
    os.chmod(SOCKET_PATH, 0o660)

    log(
        f"listening on {SOCKET_PATH} image={SANDBOX_IMAGE} runtime={SANDBOX_RUNTIME} "
        f"challenges={len(ALLOWLIST)} max_concurrent={MAX_CONCURRENT}"
    )
    try:
        server.serve_forever(poll_interval=0.5)
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        try:
            sock_path.unlink()
        except FileNotFoundError:
            pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
