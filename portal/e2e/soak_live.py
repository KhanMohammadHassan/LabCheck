#!/usr/bin/env python3
"""M15-B live-stack soak (staging check #3): 20 browsing/editing students
+ 4 concurrent submitters + 1 hostile fork-bomb submitter, all through
real nginx -> systemd portal -> execd -> runsc on labcheck-server.

Run as labcheck-web (so Seeded DB rows are service-owned) with the
release venv, execution toggled ON by the caller beforehand:

    sudo -u labcheck-web env LABCHECK_DB_PATH=/var/lib/labcheck-portal/labcheck.db \
        /opt/labcheck-portal/current/portal/.venv/bin/python3.14 \
        portal/e2e/soak_live.py

Seeds 25 throwaway users directly (bypassing login rate limits), runs
~90 s of mixed load, then deletes every soak row and verifies counts
return to the pre-soak baseline. Prints per-class latency percentiles.
"""

from __future__ import annotations

import asyncio
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "portal"))
sys.path.insert(0, str(REPO / "portal" / "app"))  # not used; app package via portal dir

import httpx  # noqa: E402

from app.auth import SESSION_COOKIE_NAME, create_session, hash_password  # noqa: E402
from app.config import load_settings  # noqa: E402
from app.db import connect_db, immediate_tx, utc_now_iso  # noqa: E402

BASE = "http://127.0.0.1"
PRIME_REF = (REPO / "data/challenges/experiment_04/Q02/reference.c").read_text()
EXP01_REF = (REPO / "data/challenges/experiment_01/Q01/reference.c").read_text()
FORK_BOMB = (
    "#define _POSIX_C_SOURCE 200809L\n"
    "#include <stdio.h>\n#include <sys/types.h>\n#include <unistd.h>\n"
    "int main(void){for(;;){pid_t p=fork(); if(p==0){for(;;){}} "
    "if(p<0){printf(\"fork_failed\\n\"); return 4;}} }\n"
)
DURATION_S = 90
SEED_PREFIX = "soak"


def pct(values: list[float], q: float) -> float:
    if not values:
        return 0.0
    s = sorted(values)
    return s[min(len(s) - 1, int(q * len(s)))]


def summary(lat: list[float]) -> str:
    return (f"n={len(lat)} p50={pct(lat, .5)*1000:.0f}ms p95={pct(lat, .95)*1000:.0f}ms "
            f"p99={pct(lat, .99)*1000:.0f}ms max={max(lat)*1000:.0f}ms" if lat else "n=0")


def seed(count: int):
    settings = load_settings()
    shared_hash = hash_password("Password1234")
    sessions = []
    conn = connect_db(settings.db_path)
    try:
        before = {
            "users": conn.execute("SELECT COUNT(*) FROM users").fetchone()[0],
            "attempts": conn.execute("SELECT COUNT(*) FROM attempts").fetchone()[0],
        }
        with immediate_tx(conn):
            for i in range(count):
                cur = conn.execute(
                    """
                    INSERT INTO users(username, email, display_name, role, password_hash, is_active, created_at)
                    VALUES (?, NULL, ?, 'student', ?, 1, ?)
                    """,
                    (f"{SEED_PREFIX}{i}", f"Soak {i}", shared_hash, utc_now_iso()),
                )
                raw, csrf = create_session(conn, int(cur.lastrowid), 24, "m15b-soak")
                sessions.append((int(cur.lastrowid), raw, csrf))
    finally:
        conn.close()
    return sessions, before


def cleanup(sessions, before) -> bool:
    settings = load_settings()
    ids = [uid for uid, _r, _c in sessions]
    conn = connect_db(settings.db_path)
    try:
        with immediate_tx(conn):
            for uid in ids:
                conn.execute("DELETE FROM attempt_test_results WHERE attempt_id IN (SELECT id FROM attempts WHERE user_id=?)", (uid,))
                conn.execute("DELETE FROM attempts WHERE user_id=?", (uid,))
                conn.execute("DELETE FROM drafts WHERE user_id=?", (uid,))
                conn.execute("DELETE FROM sessions WHERE user_id=?", (uid,))
                conn.execute("DELETE FROM users WHERE id=?", (uid,))
        after = {
            "users": conn.execute("SELECT COUNT(*) FROM users").fetchone()[0],
            "attempts": conn.execute("SELECT COUNT(*) FROM attempts").fetchone()[0],
        }
    finally:
        conn.close()
    ok = after == before
    print(f"cleanup: before={before} after={after} {'OK' if ok else 'MISMATCH'}")
    return ok


async def amain() -> int:
    sessions, before = seed(25)
    print(f"seeded 25 soak users; baseline={before}")
    by_id = {uid: (raw, csrf) for uid, raw, csrf in sessions}
    ordered_ids = [uid for uid, _r, _c in sessions]
    transport_clients = []
    metrics: dict[str, list[float]] = {"read": [], "draft": [], "submit": [], "hostile": []}
    errors = {"read": 0, "draft": 0, "submit_5xx": 0, "submit_busy_or_ratelimit": 0, "hostile_5xx": 0}
    deadline = time.monotonic() + DURATION_S
    stop = asyncio.Event()

    def make_client(idx: int) -> httpx.AsyncClient:
        c = httpx.AsyncClient(base_url=BASE, timeout=180)
        c.cookies.set(SESSION_COOKIE_NAME, sessions[idx][1])
        transport_clients.append(c)
        return c

    async def reader_editor(i: int) -> None:
        uid = ordered_ids[i]
        csrf = by_id[uid][1]
        client = make_client(i)
        version = 0
        while not stop.is_set():
            t0 = time.monotonic()
            r = await client.get("/api/challenges")
            metrics["read"].append(time.monotonic() - t0)
            if r.status_code != 200:
                errors["read"] += 1
                continue
            t0 = time.monotonic()
            r = await client.put(
                "/api/challenges/EXP04-Q02/draft",
                headers={"X-CSRF-Token": csrf},
                json={"source_code": PRIME_REF, "expected_version": version},
            )
            metrics["draft"].append(time.monotonic() - t0)
            if r.status_code == 200:
                version = int(r.json()["version"])
            else:
                errors["draft"] += 1

    async def submitter(i: int) -> None:
        uid = ordered_ids[i]
        csrf = by_id[uid][1]
        client = make_client(i)
        while not stop.is_set():
            t0 = time.monotonic()
            r = await client.post(
                "/api/challenges/EXP01-Q01/submit",
                headers={"X-CSRF-Token": csrf},
                json={"source_code": EXP01_REF},
            )
            metrics["submit"].append(time.monotonic() - t0)
            if r.status_code == 200:
                pass
            elif r.status_code in (429, 503):
                errors["submit_busy_or_ratelimit"] += 1
            else:
                errors["submit_5xx"] += 1
            await asyncio.sleep(6)

    async def hostile() -> None:
        uid = ordered_ids[24]
        csrf = by_id[uid][1]
        client = make_client(24)
        while not stop.is_set():
            t0 = time.monotonic()
            r = await client.post(
                "/api/challenges/EXP01-Q01/submit",
                headers={"X-CSRF-Token": csrf},
                json={"source_code": FORK_BOMB},
            )
            metrics["hostile"].append(time.monotonic() - t0)
            if r.status_code >= 500:
                errors["hostile_5xx"] += 1
            await asyncio.sleep(5)

    tasks = [asyncio.create_task(reader_editor(i)) for i in range(20)]
    tasks += [asyncio.create_task(submitter(i)) for i in range(20, 24)]
    tasks.append(asyncio.create_task(hostile()))
    await asyncio.sleep(DURATION_S)
    stop.set()
    await asyncio.gather(*tasks, return_exceptions=True)
    for c in transport_clients:
        await c.aclose()

    ok = True
    for key in ("read", "draft", "submit", "hostile"):
        print(f"{key}: {summary(metrics[key])}")
    print(f"errors: {errors}")
    if errors["read"] or errors["draft"] or errors["submit_5xx"] or errors["hostile_5xx"]:
        ok = False
    if not cleanup(sessions, before):
        ok = False
    print("SOAK_ALL_PASS" if ok else "SOAK_FAILURES_PRESENT")
    return 0 if ok else 1


def main() -> int:
    return asyncio.run(amain())


if __name__ == "__main__":
    raise SystemExit(main())
