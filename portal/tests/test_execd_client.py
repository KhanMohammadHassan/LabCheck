from __future__ import annotations

import asyncio
import base64
import glob
import json
import socketserver
import subprocess
import sys
import tempfile
import threading
from dataclasses import replace
from pathlib import Path

PORTAL_DIR = Path(__file__).resolve().parents[1]
REPO_ROOT = PORTAL_DIR.parent
sys.path.insert(0, str(PORTAL_DIR))

from app.challenges import load_public_challenges  # noqa: E402
from app.config import load_settings  # noqa: E402
from app.worker_client import WorkerClient  # noqa: E402

WORKER = REPO_ROOT / "build" / "labcheck_eval_worker"
CHALLENGES_DIR = REPO_ROOT / "data" / "challenges"


def _canned_run_json() -> dict:
    return {
        "compile": {
            "compiled_ok": True,
            "timed_out": False,
            "infra_error": False,
            "elapsed_ms": 42,
            "diagnostics_b64": "",
        },
        "run": {
            "infra_error": False,
            "timed_out": False,
            "output_limit_exceeded": False,
            "exited_normally": True,
            "exit_code": 0,
            "term_signal": 0,
            "elapsed_ms": 3,
            "stdout_b64": base64.b64encode(b"sq=49\n").decode("ascii"),
            "stdout_truncated": False,
            "stderr_b64": "",
            "stderr_truncated": False,
            "artifacts": [],
        },
    }


def _generate_stage1(challenge_id: str) -> dict:
    """Run the trusted local worker's Stage 1 once to build a realistic
    canned Stage-1 payload (the fake broker returns it verbatim; the
    portal then grades it with grade-batch exactly as in production)."""
    exp = int(challenge_id.split("-")[0][3:])
    q = challenge_id.split("-Q")[1]
    bundle = CHALLENGES_DIR / f"experiment_{exp:02d}" / f"Q{q}"
    meta: dict[str, str] = {}
    for line in (bundle / "meta.cfg").read_text(encoding="utf-8").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            meta[k.strip()] = v.strip()
    art_cnt = int(meta.get("file_check_count", "0"))
    arts = [meta[f"file_check_{i:02d}"] for i in range(1, art_cnt + 1)]
    ins = sorted(glob.glob(str(bundle / "tests" / "*.in")))
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        manifest = tmp_path / "manifest.txt"
        lines = [
            f"{meta['timeout_ms']} {meta['memory_limit_mb']} {meta['output_limit_bytes']} "
            f"{meta['max_open_fds']} {art_cnt}",
            *arts,
            *ins,
        ]
        manifest.write_text("\n".join(lines) + "\n", encoding="utf-8")
        proc = subprocess.run(
            [
                str(WORKER),
                "--mode", "sandbox-batch",
                "--source", str(bundle / meta["reference_solution"]),
                "--binary", str(tmp_path / "sol.bin"),
                "--work-root", str(tmp_path),
                "--manifest", str(manifest),
            ],
            capture_output=True, text=True, check=True, timeout=30,
        )
        return json.loads(proc.stdout)


class _FakeExecdHandler(socketserver.StreamRequestHandler):
    def handle(self) -> None:
        chunks = []
        while True:
            data = self.rfile.read(65536)
            if not data:
                break
            chunks.append(data)
        payload = json.loads(b"".join(chunks).decode("utf-8"))
        self.server.payloads.append(payload)  # type: ignore[attr-defined]
        if payload["mode"] == "run":
            resp = {"ok": True, "job_id": "fake-run", "run": _canned_run_json()}
        else:
            resp = {"ok": True, "job_id": "fake-eval",
                    "stage1": self.server.stage1}  # type: ignore[attr-defined]
        self.wfile.write((json.dumps(resp) + "\n").encode("utf-8"))
        self.wfile.flush()


class _FakeExecd(socketserver.ThreadingMixIn, socketserver.UnixStreamServer):
    daemon_threads = True

    def __init__(self, path: str, stage1: dict):
        self.payloads: list[dict] = []
        self.stage1 = stage1
        super().__init__(path, _FakeExecdHandler)


def test_execd_client_run_and_evaluate(tmp_path: Path):
    challenges = load_public_challenges(CHALLENGES_DIR)
    ch_exp04 = challenges["EXP04-Q02"]
    stage1 = _generate_stage1("EXP04-Q02")

    sock_path = str(tmp_path / "execd.sock")
    server = _FakeExecd(sock_path, stage1)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        settings = replace(
            load_settings(),
            exec_mode="execd",
            execd_sock=Path(sock_path),
            challenges_dir=CHALLENGES_DIR,
            worker_bin=WORKER,
        )
        client = WorkerClient(settings)

        square = '#include <stdio.h>\nint main(void){int n; scanf("%d",&n); printf("sq=%d\\n", n*n); return 0;}\n'
        outcome = asyncio.run(client.run_custom(11, ch_exp04, square, "7\n"))
        assert outcome.compiled_ok is True
        assert outcome.stdout_text == "sq=49\n"

        reference = (CHALLENGES_DIR / "experiment_04" / "Q02" / "reference.c").read_text(encoding="utf-8")
        grade = asyncio.run(client.evaluate_submission(11, ch_exp04, reference))
        assert grade.status == "ACCEPTED"
        assert grade.passed_tests == grade.total_tests == 8
    finally:
        server.shutdown()
        server.server_close()

    # Broker contract: strict payloads with portal-supplied bounded limits.
    assert [p["mode"] for p in server.payloads] == ["run", "evaluate"]
    run_payload, eval_payload = server.payloads
    assert run_payload["challenge_id"] == "EXP04-Q02"
    assert run_payload["stdin_text"] == "7\n"
    assert eval_payload["artifacts"] == list(ch_exp04.file_checks)
    assert eval_payload["timeout_ms"] == ch_exp04.timeout_ms
    assert "stdin_text" not in eval_payload
