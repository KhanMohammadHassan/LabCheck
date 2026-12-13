#!/usr/bin/env python3
"""Stage-2 no-execution proof (Gate D2/F2, ChatGPT Finding 2).

Generates a real Stage-1 payload with the local worker, then runs the
trusted grade-batch under `strace -f -e trace=execve` and asserts the
only execve is the worker itself (no compiler, no student binary, no
shell). Requires strace on the host (apt-get install -y strace);
prints SKIP if unavailable. Run on labcheck-server.
"""

from __future__ import annotations

import glob
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
WORKER = REPO / "build" / "labcheck_eval_worker"
CH = REPO / "data" / "challenges"


def main() -> int:
    strace = shutil.which("strace")
    if not strace:
        print("SKIP: strace not installed (apt-get install -y strace)")
        return 0
    bundle = CH / "experiment_04" / "Q02"
    meta: dict[str, str] = {}
    for line in (bundle / "meta.cfg").read_text().splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            meta[k.strip()] = v.strip()
    ins = sorted(glob.glob(str(bundle / "tests" / "*.in")))
    with tempfile.TemporaryDirectory(prefix="lc-noexec-") as td:
        tmp = Path(td)
        manifest = tmp / "manifest.txt"
        manifest.write_text(
            f"{meta['timeout_ms']} {meta['memory_limit_mb']} {meta['output_limit_bytes']} "
            f"{meta['max_open_fds']} 0\n" + "\n".join(ins) + "\n"
        )
        p1 = subprocess.run(
            [str(WORKER), "--mode", "sandbox-batch",
             "--source", str(bundle / "reference.c"),
             "--binary", str(tmp / "sol.bin"),
             "--work-root", str(tmp),
             "--manifest", str(manifest)],
            capture_output=True, text=True, check=True, timeout=60,
        )
        s1 = tmp / "stage1.json"
        s1.write_text(p1.stdout)
        log = tmp / "strace.log"
        proc = subprocess.run(
            [strace, "-f", "-e", "trace=execve,execveat", "-o", str(log),
             str(WORKER), "--mode", "grade-batch",
             "--challenges-root", str(CH),
             "--challenge-id", "EXP04-Q02",
             "--stage1-json", str(s1)],
            capture_output=True, text=True, timeout=60,
        )
        graded = json.loads(proc.stdout) if proc.returncode == 0 else {}
        trace_lines = log.read_text(errors="replace").splitlines()
        execs = [ln for ln in trace_lines if "execve(" in ln or "execveat(" in ln]
        print(f"grade-batch exit={proc.returncode} status={graded.get('status')}")
        print(f"execve/execveat lines under strace: {len(execs)}")
        for ln in execs:
            print(" ", ln[:200])
        others = [ln for ln in execs if "labcheck_eval_worker" not in ln]
        ok = proc.returncode == 0 and graded.get("status") == "ACCEPTED" and not others
        print("PASS: grade-batch spawned no process (worker execve only)" if ok
              else "FAIL: unexpected execve or grade failure")
        if not ok:
            return 1

        # Malicious artifact-as-data (F2 second half): an ELF-looking
        # artifact in Stage-1 must be treated purely as bytes to compare,
        # never executed, and must not crash or be accepted.
        import base64

        elf_bytes = b"\x7fELF" + b"\x00" * 200
        evil_run = {
            "infra_error": False, "timed_out": False,
            "output_limit_exceeded": False, "exited_normally": True,
            "exit_code": 0, "term_signal": 0, "elapsed_ms": 1,
            "stdout_truncated": False,
            "stdout_b64": base64.b64encode(b"Encrypted data: x\nDecrypted message: x\n").decode(),
            "stderr_truncated": False, "stderr_b64": "",
            "artifacts": [{
                "rel_path": "encrypted.txt", "exists": True,
                "is_regular_file": True, "size_exceeded": False,
                "size_bytes": len(elf_bytes),
                "data_b64": base64.b64encode(elf_bytes).decode(),
            }],
        }
        evil = {
            "compile": {"compiled_ok": True, "timed_out": False, "infra_error": False,
                        "diagnostics_b64": ""},
            "runs": [{"test_index": i, **evil_run} for i in range(1, 6)],
        }
        s2 = tmp / "stage1_evil.json"
        s2.write_text(json.dumps(evil))
        log2 = tmp / "strace2.log"
        proc2 = subprocess.run(
            [strace, "-f", "-e", "trace=execve,execveat", "-o", str(log2),
             str(WORKER), "--mode", "grade-batch",
             "--challenges-root", str(CH),
             "--challenge-id", "EXP12-Q01",
             "--stage1-json", str(s2)],
            capture_output=True, text=True, timeout=60,
        )
        graded2 = json.loads(proc2.stdout) if proc2.returncode == 0 else {}
        execs2 = [ln for ln in log2.read_text(errors="replace").splitlines()
                  if "execve(" in ln or "execveat(" in ln]
        others2 = [ln for ln in execs2 if "labcheck_eval_worker" not in ln]
        print(f"evil-artifact grade exit={proc2.returncode} status={graded2.get('status')} "
              f"execve_lines={len(execs2)} others={len(others2)}")
        ok2 = proc2.returncode == 0 and graded2.get("status") not in (None, "ACCEPTED", "INFRA_ERROR") and not others2
        print("PASS: malicious artifact treated as data (compared, not executed, clean FAILED)"
              if ok2 else "FAIL: malicious artifact handling")
        return 0 if ok2 else 1


if __name__ == "__main__":
    raise SystemExit(main())
