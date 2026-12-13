#!/usr/bin/env python3
"""M14-D load + backup/restore drill (run as root on labcheck-server).

    sudo portal/.venv/bin/python3.14 execd/tests/load_m14d.py

Phase 1 (portal, in-process ASGI, production single-loop topology):
  seeded 50 users with DB-created sessions (no login-rate-limit noise);
  staged reader load (10/25/50 virtual users GET list+dashboard),
  editor load (10/25/50 concurrent draft-save chains), and execution
  load (1/2/3 concurrent submits through the local worker), recording
  p50/p95/p99 latencies and error counts per stage.
Phase 2 (execd socket, the production sandbox path): 3-way concurrent
  EXP04 evaluates steady-state + a 10-socket burst; asserts all succeed
  and no containers leak.
Phase 3: online SQLite backup → restore onto a fresh path → new app
  instance reads the restored users/drafts/attempts identically.

Honest decomposition: Phase 1 execution uses local_dev (host worker
subprocesses, same C core); Phase 2 covers the real sandbox queue.
Full-stack (portal-process -> execd) load is the M15 staging run.
"""

from __future__ import annotations

import asyncio
import base64
import json
import os
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PORTAL_DIR = REPO / "portal"
sys.path.insert(0, str(PORTAL_DIR))

import httpx  # noqa: E402

from app.auth import SESSION_COOKIE_NAME, create_session, hash_password  # noqa: E402
from app.config import Settings  # noqa: E402
from app.db import backup_db, connect_db, immediate_tx, init_db, utc_now_iso  # noqa: E402
from app.main import create_app  # noqa: E402

DB_PATH = Path(os.getenv("M14D_DB", "/tmp/m14d-load.db"))
SOCK = "/run/labcheck-execd/execd.sock"
PRIME_REF = (REPO / "data/challenges/experiment_04/Q02/reference.c").read_text()
EXP01_REF = (REPO / "data/challenges/experiment_01/Q01/reference.c").read_text()


def pct(values: list[float], q: float) -> float:
    if not values:
        return 0.0
    s = sorted(values)
    idx = min(len(s) - 1, int(q * len(s)))
    return s[idx]


def stats(values: list[float]) -> dict:
    return {
        "n": len(values),
        "p50_ms": round(pct(values, 0.50) * 1000, 1),
        "p95_ms": round(pct(values, 0.95) * 1000, 1),
        "p99_ms": round(pct(values, 0.99) * 1000, 1),
        "max_ms": round(max(values) * 1000, 1) if values else 0.0,
    }


def mem_snapshot() -> dict:
    out = {}
    for line in Path("/proc/meminfo").read_text().splitlines():
        if line.startswith(("MemAvailable:", "MemFree:", "SwapFree:")):
            k, v = line.split(":", 1)
            out[k] = int(v.split()[0]) // 1024  # MiB
    out["loadavg"] = Path("/proc/loadavg").read_text().split()[0]
    return out


def seed_users(count: int) -> list[tuple[int, str, str]]:
    """Insert users + sessions directly; return [(user_id, raw_token, csrf)]."""
    if DB_PATH.exists():
        DB_PATH.unlink()
    init_db(DB_PATH)
    shared_hash = hash_password("Password1234")
    sessions: list[tuple[int, str, str]] = []
    conn = connect_db(DB_PATH)
    try:
        with immediate_tx(conn):
            for i in range(count):
                cur = conn.execute(
                    """
                    INSERT INTO users(username, email, display_name, role, password_hash, is_active, created_at)
                    VALUES (?, NULL, ?, 'student', ?, 1, ?)
                    """,
                    (f"load{i}", f"Load {i}", shared_hash, utc_now_iso()),
                )
                raw, csrf = create_session(conn, int(cur.lastrowid), 24, "m14d-load")
                sessions.append((int(cur.lastrowid), raw, csrf))
    finally:
        conn.close()
    return sessions


def make_settings(db_path: Path) -> Settings:
    return Settings(
        repo_root=REPO,
        challenges_dir=REPO / "data" / "challenges",
        worker_bin=REPO / "build" / "labcheck_eval_worker",
        db_path=db_path,
        cookie_secure=False,
        session_ttl_hours=24,
        exec_mode="local_dev",
        max_concurrent_exec=3,
        max_source_bytes=65536,
        max_stdin_bytes=65536,
        max_body_bytes=262144,
        enabled_challenge_ids=None,
    )


async def phase_portal_load(app, sessions, results) -> None:
    transport = httpx.ASGITransport(app=app, raise_app_exceptions=False)
    clients = []
    for _uid, raw, _csrf in sessions:
        c = httpx.AsyncClient(transport=transport, base_url="http://test")
        c.cookies.set(SESSION_COOKIE_NAME, raw)
        clients.append(c)
    try:
        # --- Readers: list + dashboard page ---
        for level in (10, 25, 50):
            lat: list[float] = []
            errors = 0

            async def reader(i: int, deadline: float) -> None:
                nonlocal errors
                client = clients[i % len(clients)]
                while time.monotonic() < deadline:
                    t0 = time.monotonic()
                    r1 = await client.get("/api/challenges")
                    r2 = await client.get("/dashboard")
                    lat.append(time.monotonic() - t0)
                    if r1.status_code != 200 or r2.status_code != 200:
                        errors += 1

            deadline = time.monotonic() + 20
            await asyncio.gather(*(reader(i, deadline) for i in range(level)))
            results[f"readers_{level}"] = {**stats(lat), "errors": errors}
            print(f"readers@{level}: {results[f'readers_{level}']}", flush=True)

        # --- Editors: per-user draft version chains ---
        csrf_by_uid = {uid: csrf for uid, _raw, csrf in sessions}
        versions = {uid: 0 for uid, _r, _c in sessions}

        for level in (10, 25, 50):
            lat = []
            errors = 0

            async def editor(i: int, deadline: float) -> None:
                nonlocal errors
                uid = sessions[i % len(sessions)][0]
                client = clients[i % len(clients)]
                csrf = csrf_by_uid[uid]
                while time.monotonic() < deadline:
                    t0 = time.monotonic()
                    r = await client.put(
                        "/api/challenges/EXP04-Q02/draft",
                        headers={"X-CSRF-Token": csrf},
                        json={
                            "source_code": PRIME_REF,
                            "expected_version": versions[uid],
                        },
                    )
                    lat.append(time.monotonic() - t0)
                    if r.status_code != 200:
                        errors += 1
                        break
                    versions[uid] = int(r.json()["version"])

            deadline = time.monotonic() + 15
            await asyncio.gather(*(editor(i, deadline) for i in range(level)))
            results[f"editors_{level}"] = {**stats(lat), "errors": errors}
            print(f"editors@{level}: {results[f'editors_{level}']}", flush=True)

        # --- Execution: concurrent submits (EXP01 reference, fast) ---
        # Distinct users per level (exec rate limit is 12/min/user; the
        # module-global limiter is shared across phases in-process).
        user_cursor = 0
        for level in (1, 2, 3):
            lat = []
            errors = 0
            rounds = 8
            level_users = list(range(user_cursor, user_cursor + level))
            user_cursor += level

            async def submitter(i: int) -> None:
                nonlocal errors
                uid = sessions[i][0]
                client = clients[i]
                csrf = csrf_by_uid[uid]
                for _ in range(rounds):
                    t0 = time.monotonic()
                    r = await client.post(
                        "/api/challenges/EXP01-Q01/submit",
                        headers={"X-CSRF-Token": csrf},
                        json={"source_code": EXP01_REF},
                    )
                    lat.append(time.monotonic() - t0)
                    if r.status_code != 200 or r.json().get("status") != "ACCEPTED":
                        errors += 1

            await asyncio.gather(*(submitter(i) for i in level_users))
            results[f"exec_submit_c{level}"] = {**stats(lat), "errors": errors}
            print(f"exec_submit@{level}: {results[f'exec_submit_c{level}']}", flush=True)
    finally:
        for c in clients:
            await c.aclose()


def socket_call(payload: dict) -> dict:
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


def phase_execd_load(results: dict) -> None:
    payload = {
        "mode": "evaluate", "challenge_id": "EXP04-Q02", "source_code": PRIME_REF,
        "timeout_ms": 1000, "memory_mb": 256, "output_limit_bytes": 65536,
        "max_open_fds": 64, "artifacts": [],
    }
    # Steady 3-way concurrency (the execd semaphore width).
    lat: list[float] = []
    errors = 0
    lock = threading.Lock()

    def worker() -> None:
        nonlocal errors
        for _ in range(6):
            t0 = time.monotonic()
            resp = socket_call(payload)
            with lock:
                lat.append(time.monotonic() - t0)
                if resp.get("ok") is not True:
                    errors += 1

    threads = [threading.Thread(target=worker) for _ in range(3)]
    for t in threads:
        t.start()
    for t in threads:
        t.join(timeout=180)
    results["execd_c3"] = {**stats(lat), "errors": errors}
    print(f"execd_c3: {results['execd_c3']}", flush=True)
    assert errors == 0 and len(lat) == 18

    # Burst: 10 simultaneous sockets (connection cap 16, exec queue 3).
    burst_lat: list[float] = []
    burst_errors = 0

    def burst_worker() -> None:
        nonlocal burst_errors
        t0 = time.monotonic()
        resp = socket_call(payload)
        with lock:
            burst_lat.append(time.monotonic() - t0)
            if resp.get("ok") is not True:
                burst_errors += 1

    bthreads = [threading.Thread(target=burst_worker) for _ in range(10)]
    t0 = time.monotonic()
    for t in bthreads:
        t.start()
    for t in bthreads:
        t.join(timeout=180)
    results["execd_burst10"] = {**stats(burst_lat), "errors": burst_errors,
                                "wall_s": round(time.monotonic() - t0, 1)}
    print(f"execd_burst10: {results['execd_burst10']}", flush=True)
    assert burst_errors == 0 and len(burst_lat) == 10

    ps = subprocess.run(["docker", "ps", "-aq", "--filter", "name=labcheck-job-"],
                        capture_output=True, text=True, timeout=30)
    leftovers = ps.stdout.strip()
    results["execd_leftover_containers"] = leftovers
    assert not leftovers, leftovers


async def phase_backup_restore(results: dict) -> None:
    backup = Path("/tmp/m14d-backup.db")
    restored = Path("/tmp/m14d-restored.db")
    for p in (backup, restored):
        p.unlink(missing_ok=True)
    backup_db(DB_PATH, backup)
    assert backup.exists() and backup.stat().st_size > 0
    # Integrity of the backup file itself.
    conn = connect_db(backup)
    try:
        integrity = conn.execute("PRAGMA integrity_check").fetchone()[0]
        before = {
            "users": conn.execute("SELECT COUNT(*) FROM users").fetchone()[0],
            "attempts": conn.execute("SELECT COUNT(*) FROM attempts").fetchone()[0],
            "drafts": conn.execute("SELECT COUNT(*) FROM drafts").fetchone()[0],
        }
    finally:
        conn.close()
    assert integrity == "ok", integrity
    # Restore onto a fresh path and read through a NEW app instance.
    restored.write_bytes(backup.read_bytes())
    settings2 = make_settings(restored)
    app2 = create_app(settings2)
    transport = httpx.ASGITransport(app=app2, raise_app_exceptions=False)
    async with httpx.AsyncClient(transport=transport, base_url="http://test") as client:
        r = await client.post(
            "/api/auth/login",
            json={"username": "load0", "password": "Password1234"},
        )
        assert r.status_code == 200, r.text[:200]
        conn2 = connect_db(restored)
        try:
            after = {
                "users": conn2.execute("SELECT COUNT(*) FROM users").fetchone()[0],
                "attempts": conn2.execute("SELECT COUNT(*) FROM attempts").fetchone()[0],
                "drafts": conn2.execute("SELECT COUNT(*) FROM drafts").fetchone()[0],
            }
        finally:
            conn2.close()
    assert after == before, (before, after)
    results["backup_restore"] = {"integrity": integrity, "before": before, "after": after}
    print(f"backup_restore: {results['backup_restore']}", flush=True)


async def amain() -> dict:
    results: dict = {"mem_at_start": mem_snapshot()}
    sessions = seed_users(50)
    settings = make_settings(DB_PATH)
    app = create_app(settings)
    await phase_portal_load(app, sessions, results)
    results["mem_after_portal"] = mem_snapshot()
    await phase_backup_restore(results)
    return results


def main() -> int:
    if os.geteuid() != 0:
        print("must run as root (execd socket + docker checks)", file=sys.stderr)
        return 2
    results = asyncio.run(amain())
    phase_execd_load(results)
    results["mem_at_end"] = mem_snapshot()
    out = Path(os.getenv("M14D_REPORT", "/tmp/m14d-load.json"))
    out.write_text(json.dumps(results, indent=2))
    print(f"LOAD_REPORT {out}")
    print("M14D_ALL_PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
