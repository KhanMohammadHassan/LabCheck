"""Full 21-bundle parity through labcheck-execd (Stage1 runsc -> Stage2 grade-batch).
Run as root on labcheck-server. Trusted harness only: reads reference.c
server-side like verify_challenges does; never exposed to students."""
import json
import socket
import subprocess
import tempfile
import time
from pathlib import Path

CH = Path("/home/labadmin/LabCheck/data/challenges")
WORKER = "/home/labadmin/LabCheck/build/labcheck_eval_worker"
SOCK = "/run/labcheck-execd/execd.sock"


def call(payload):
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.settimeout(120)
        s.connect(SOCK)
        s.sendall((json.dumps(payload) + "\n").encode())
        s.shutdown(socket.SHUT_WR)
        chunks = []
        while True:
            d = s.recv(65536)
            if not d:
                break
            chunks.append(d)
    return json.loads(b"".join(chunks).decode())


def main():
    bundles = sorted(CH.glob("experiment_*/Q*"))
    assert len(bundles) == 21, len(bundles)
    total = 0
    started = time.monotonic()
    for b in bundles:
        meta = {}
        for line in (b / "meta.cfg").read_text().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                meta[k.strip()] = v.strip()
        cid = meta["id"]
        art_cnt = int(meta.get("file_check_count", "0"))
        arts = [meta[f"file_check_{i:02d}"] for i in range(1, art_cnt + 1)]
        ref = (b / meta["reference_solution"]).read_text()
        t0 = time.monotonic()
        resp = call({
            "mode": "evaluate", "challenge_id": cid, "source_code": ref,
            "timeout_ms": int(meta["timeout_ms"]), "memory_mb": int(meta["memory_limit_mb"]),
            "output_limit_bytes": int(meta["output_limit_bytes"]),
            "max_open_fds": int(meta["max_open_fds"]), "artifacts": arts,
        })
        assert resp.get("ok") is True, (cid, resp)
        with tempfile.TemporaryDirectory() as td:
            s1 = Path(td) / "stage1.json"
            s1.write_text(json.dumps(resp["stage1"]))
            proc = subprocess.run([WORKER, "--mode", "grade-batch", "--challenges-root", str(CH),
                                   "--challenge-id", cid, "--stage1-json", str(s1)],
                                  capture_output=True, text=True, timeout=30)
            assert proc.returncode == 0, (cid, proc.stderr)
            res = json.loads(proc.stdout)
        ok = res["status"] == "ACCEPTED" and res["passed_tests"] == res["total_tests"]
        total += res["total_tests"]
        print(f"{cid}: {res['status']} {res['passed_tests']}/{res['total_tests']} "
              f"({time.monotonic() - t0:.2f}s) {'OK' if ok else 'FAIL'}", flush=True)
        assert ok, (cid, res)
    print(f"PARITY_ALL_21_OK total_tests={total} wall={time.monotonic() - started:.1f}s")


if __name__ == "__main__":
    main()
