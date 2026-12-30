#!/usr/bin/env python3
"""ASAN/UBSan fuzz for the trusted grade-batch C JSON parser (Gate D2/B4).

Builds labcheck_eval_worker with sanitizers into a temp dir, then feeds
malformed Stage-1 JSON payloads to grade-batch. Every payload must fail
cleanly (non-zero exit, no sanitizer report, no hang/crash signal other
than controlled exit). Run on labcheck-server:

    python3 execd/tests/fuzz_grade_batch.py
"""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CHALLENGES = REPO / "data" / "challenges"


def build_asan_worker(dst: Path) -> None:
    cmd = [
        "gcc", "-std=c11", "-Wall", "-Wextra", "-O1", "-g",
        "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
        "-D_POSIX_C_SOURCE=200809L", f"-I{REPO / 'include'}",
        str(REPO / "src" / "eval_worker_main.c"),
        str(REPO / "src" / "challenge.c"),
        str(REPO / "src" / "compiler.c"),
        str(REPO / "src" / "process_runner.c"),
        str(REPO / "src" / "evaluator.c"),
        "-lm", "-o", str(dst),
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
    if proc.returncode != 0:
        print(proc.stdout[-2000:])
        print(proc.stderr[-3000:])
        raise SystemExit("ASAN worker build failed")


def payloads() -> list[tuple[str, bytes]]:
    valid = {
        "compile": {"compiled_ok": True, "timed_out": False, "infra_error": False,
                    "diagnostics_b64": ""},
        "runs": [{"test_index": 1, "infra_error": False, "timed_out": False,
                  "output_limit_exceeded": False, "exited_normally": True,
                  "exit_code": 0, "term_signal": 0, "elapsed_ms": 1,
                  "stdout_truncated": False, "stdout_b64": "aGk=",
                  "stderr_truncated": False, "stderr_b64": "",
                  "artifacts": []}],
    }
    valid_s = json.dumps(valid)
    return [
        ("deep_nesting_unknown_key",
         ('{"compile":' + json.dumps(valid["compile"]) + ',"runs":[],"x":' + "[" * 10000 + "]" * 10000 + "}").encode()),
        ("truncated_string", b'{"compile":{"compiled_ok":true,"diagnostics_b64":"abc'),
        ("invalid_unicode_escape", b'{"compile":{"compiled_ok":true,"diagnostics_b64":"\\uZZZZ"},"runs":[]}'),
        ("embedded_nul", valid_s.encode()[:80] + b"\x00" + valid_s.encode()[80:]),
        ("huge_integer", valid_s.replace("1", "9" * 40, 1).encode()),
        ("invalid_base64", valid_s.replace("aGk=", "!!!not-base64!!!").encode()),
        ("trailing_garbage", (valid_s + " garbage").encode()),
        ("duplicate_keys", ('{"compile":' + json.dumps(valid["compile"]) + ',"compile":' + json.dumps(valid["compile"]) + ',"runs":[]}').encode()),
        ("oversized_9mib", (valid_s + " " * (9 * 1024 * 1024)).encode()),
        ("empty_file", b""),
        ("just_brackets", b"[[[[[[[[[[[[[[[["),
        ("negative_huge_elapsed", valid_s.replace('"elapsed_ms": 1', '"elapsed_ms": -999999999999999999999').encode()),
    ]


def main() -> int:
    failures: list[str] = []
    with tempfile.TemporaryDirectory(prefix="lc-fuzz-") as td:
        tmp = Path(td)
        worker = tmp / "labcheck_eval_worker_asan"
        print(f"building ASAN worker -> {worker}")
        build_asan_worker(worker)
        for name, data in payloads():
            stage1 = tmp / f"{name}.json"
            stage1.write_bytes(data)
            try:
                proc = subprocess.run(
                    [str(worker), "--mode", "grade-batch",
                     "--challenges-root", str(CHALLENGES),
                     "--challenge-id", "EXP04-Q02",
                     "--stage1-json", str(stage1)],
                    capture_output=True, text=True, timeout=20,
                )
                out = proc.stdout + proc.stderr
                # Clean outcomes: (a) parse rejection = non-zero exit, or
                # (b) semantic rejection = exit 0 with status INFRA_ERROR
                # JSON (grade-batch design). Both must be sanitizer-clean
                # and signal-free.
                semantic_reject = False
                if proc.returncode == 0:
                    try:
                        semantic_reject = json.loads(proc.stdout).get("status") == "INFRA_ERROR"
                    except ValueError:
                        semantic_reject = False
                clean = (
                    (proc.returncode != 0 or semantic_reject)
                    and "AddressSanitizer" not in out
                    and "runtime error:" not in out
                    and proc.returncode >= 0  # no signal death (negative)
                )
                status = "PASS" if clean else "FAIL"
                print(f"[{status}] {name}: exit={proc.returncode} sig={-proc.returncode if proc.returncode < 0 else 0}")
                if not clean:
                    failures.append(name)
                    print(out[:800])
            except subprocess.TimeoutExpired:
                print(f"[FAIL] {name}: timeout")
                failures.append(name)
    print("ALL PASS" if not failures else f"FAILURES: {failures}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
