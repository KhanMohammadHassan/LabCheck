from __future__ import annotations

import base64
import glob
import json
import os
import subprocess
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
WORKER = REPO_ROOT / "build" / "labcheck_eval_worker"
CHALLENGES_DIR = REPO_ROOT / "data" / "challenges"


def test_worker_parity_all_21_bundles():
    bundles = sorted(CHALLENGES_DIR.glob("experiment_*/Q*"))
    assert len(bundles) == 21
    total_tests = 0

    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        for b in bundles:
            meta: dict[str, str] = {}
            for line in (b / "meta.cfg").read_text(encoding="utf-8").splitlines():
                if "=" in line:
                    k, v = line.split("=", 1)
                    meta[k.strip()] = v.strip()
            cid = meta["id"]
            art_cnt = int(meta.get("file_check_count", "0"))
            arts = [meta[f"file_check_{i:02d}"] for i in range(1, art_cnt + 1)]
            ins = sorted(glob.glob(str(b / "tests" / "*.in")))

            manifest = tmp_path / f"{cid}.manifest"
            lines = [
                f"{meta['timeout_ms']} {meta['memory_limit_mb']} {meta['output_limit_bytes']} {meta['max_open_fds']} {art_cnt}",
                *arts,
                *ins,
            ]
            manifest.write_text("\n".join(lines) + "\n", encoding="utf-8")

            s1_out = tmp_path / f"{cid}.s1.json"
            p1 = subprocess.run(
                [
                    str(WORKER),
                    "--mode",
                    "sandbox-batch",
                    "--source",
                    str(b / meta["reference_solution"]),
                    "--binary",
                    str(tmp_path / f"{cid}.bin"),
                    "--work-root",
                    str(tmp_path),
                    "--manifest",
                    str(manifest),
                ],
                capture_output=True,
                text=True,
                check=True,
            )
            s1_out.write_text(p1.stdout, encoding="utf-8")

            p2 = subprocess.run(
                [
                    str(WORKER),
                    "--mode",
                    "grade-batch",
                    "--challenges-root",
                    str(CHALLENGES_DIR),
                    "--challenge-id",
                    cid,
                    "--stage1-json",
                    str(s1_out),
                ],
                capture_output=True,
                text=True,
                check=True,
            )
            res = json.loads(p2.stdout)
            assert res["status"] == "ACCEPTED", (cid, res)
            assert res["passed_tests"] == res["total_tests"] == len(ins)
            total_tests += res["total_tests"]

    assert total_tests == 112


def test_worker_nul_bytes_invalid_utf8_compile_error_tle_and_exp12_symlink():
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        stdin_file = tmp_path / "empty.in"
        stdin_file.write_text("", encoding="utf-8")

        # 1. NUL byte & invalid UTF-8 preserved via Base64
        nul_src = tmp_path / "nul.c"
        nul_src.write_text(
            '#include <stdio.h>\nint main(void){ fwrite("\\x41\\x00\\xff" "B", 1, 4, stdout); return 0; }\n',
            encoding="utf-8",
        )
        r = subprocess.run(
            [
                str(WORKER),
                "--mode",
                "sandbox-run",
                "--source",
                str(nul_src),
                "--binary",
                str(tmp_path / "nul.bin"),
                "--work-root",
                str(tmp_path),
                "--stdin",
                str(stdin_file),
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        d = json.loads(r.stdout)
        assert d["compile"]["compiled_ok"] is True
        raw_out = base64.b64decode(d["run"]["stdout_b64"])
        assert raw_out == b"A\x00\xffB"

        # 2. Infinite loop -> TLE
        tle_src = tmp_path / "tle.c"
        tle_src.write_text("int main(void){ while(1){} return 0; }\n", encoding="utf-8")
        r_tle = subprocess.run(
            [
                str(WORKER),
                "--mode",
                "sandbox-run",
                "--source",
                str(tle_src),
                "--binary",
                str(tmp_path / "tle.bin"),
                "--work-root",
                str(tmp_path),
                "--stdin",
                str(stdin_file),
                "--timeout-ms",
                "300",
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        assert json.loads(r_tle.stdout)["run"]["timed_out"] is True

        # 3. EXP12-Q01 symlink artifact attack rejected
        sym_src = tmp_path / "sym.c"
        sym_src.write_text(
            '#define _POSIX_C_SOURCE 200809L\n'
            '#include <stdio.h>\n#include <unistd.h>\n'
            'int main(void){ symlink("/etc/passwd", "encrypted.txt"); '
            'printf("Encrypted data: x\\nDecrypted message: x\\n"); return 0; }\n',
            encoding="utf-8",
        )
        exp12_in = sorted(glob.glob(str(CHALLENGES_DIR / "experiment_12/Q01/tests/*.in")))
        manifest = tmp_path / "exp12.manifest"
        manifest.write_text(
            "\n".join(["1000 256 65536 64 1", "encrypted.txt", *exp12_in]) + "\n",
            encoding="utf-8",
        )
        p1 = subprocess.run(
            [
                str(WORKER),
                "--mode",
                "sandbox-batch",
                "--source",
                str(sym_src),
                "--binary",
                str(tmp_path / "sym.bin"),
                "--work-root",
                str(tmp_path),
                "--manifest",
                str(manifest),
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        s1_path = tmp_path / "exp12.s1.json"
        s1_path.write_text(p1.stdout, encoding="utf-8")
        p2 = subprocess.run(
            [
                str(WORKER),
                "--mode",
                "grade-batch",
                "--challenges-root",
                str(CHALLENGES_DIR),
                "--challenge-id",
                "EXP12-Q01",
                "--stage1-json",
                str(s1_path),
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        res = json.loads(p2.stdout)
        assert res["status"] == "FAILED"
        for t in res["tests"]:
            assert t["status"] in {"WRONG_ANSWER", "FILE_OUTPUT_MISMATCH"}
            if t["status"] == "FILE_OUTPUT_MISMATCH":
                assert "not a regular file" in t["detail"]
