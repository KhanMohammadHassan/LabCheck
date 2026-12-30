"""Gate B2 concurrency proof (Gemini B3 / ChatGPT F11).

Hammers the portal with concurrent draft saves + submissions across
5 students (plus a same-user double-submit race) and asserts:
- zero 5xx / zero sqlite errors surfaced,
- per-user attempt_no sequences are contiguous with no duplicates/gaps,
- no draft writes are lost (final version = 3 per user),
- attempts/drafts survive an app restart (new app instance, same DB).

Runs on ONE event loop via httpx.AsyncClient (the production topology:
single Uvicorn worker/loop, sync endpoints in the threadpool). Sharing
one app across multiple TestClients would bind the Worker's asyncio
primitives to foreign loops — a test-harness artefact, not app behavior.

DB design under test (already in code): per-request connections
(get_db yield+close), isolation_level=None (autocommit), and short
BEGIN IMMEDIATE transactions that never span the awaited grading call
(submit allocates attempt_no only after grading completes).
"""

from __future__ import annotations

import asyncio
import sys
from pathlib import Path

import httpx

PORTAL_DIR = Path(__file__).resolve().parents[1]
REPO_ROOT = PORTAL_DIR.parent
sys.path.insert(0, str(PORTAL_DIR))

from app.auth import hash_password, hash_token  # noqa: E402
from app.config import Settings  # noqa: E402
from app.db import connect_db, immediate_tx, init_db, utc_now_iso  # noqa: E402
from app.main import create_app  # noqa: E402

PRIME_C = (
    "#include <stdio.h>\n"
    "int main(void){\n"
    "  int n; if(scanf(\"%d\", &n)!=1) return 0;\n"
    "  if(n<=1){ printf(\"%d is not a prime number.\\n\", n); return 0; }\n"
    "  for(int i=2; i*i<=n; i++){\n"
    "    if(n%i==0){ printf(\"%d is not a prime number.\\n\", n); return 0; }\n"
    "  }\n"
    "  printf(\"%d is a prime number.\\n\", n);\n"
    "  return 0;\n"
    "}\n"
)

USERS = [f"student{i}" for i in range(5)]


def _make_settings(tmp_path: Path) -> Settings:
    return Settings(
        repo_root=REPO_ROOT,
        challenges_dir=REPO_ROOT / "data" / "challenges",
        worker_bin=REPO_ROOT / "build" / "labcheck_eval_worker",
        db_path=tmp_path / "gate_b2.db",
        cookie_secure=False,
        session_ttl_hours=24,
        exec_mode="local_dev",
        max_concurrent_exec=3,
        max_source_bytes=65536,
        max_stdin_bytes=65536,
        max_body_bytes=262144,
        enabled_challenge_ids=frozenset({"EXP01-Q01", "EXP04-Q02"}),
    )


def _seed(db_path: Path) -> None:
    init_db(db_path)
    conn = connect_db(db_path)
    with immediate_tx(conn):
        conn.execute(
            """
            INSERT INTO users(username, email, display_name, role, password_hash, is_active, created_at)
            VALUES ('instructor', 'inst@example.com', 'Instructor', 'admin', ?, 1, ?)
            """,
            (hash_password("AdminPass12345"), utc_now_iso()),
        )
        for i in range(5):
            conn.execute(
                """
                INSERT INTO invites(code_hash, role, cohort, max_uses, used_count, created_at)
                VALUES (?, 'student', 'FE-E-2026', 1, 0, ?)
                """,
                (hash_token(f"INVITE-B2-{i}"), utc_now_iso()),
            )
    conn.close()


def test_gate_b2_concurrent_drafts_and_submits(tmp_path: Path):
    asyncio.run(_run(tmp_path))


async def _run(tmp_path: Path) -> None:
    settings = _make_settings(tmp_path)
    _seed(settings.db_path)
    app = create_app(settings)
    transport = httpx.ASGITransport(app=app, raise_app_exceptions=False)

    user_ids: dict[str, int] = {}
    csrf_by_user: dict[str, str] = {}
    async with httpx.AsyncClient(transport=transport, base_url="http://test") as _probe:
        pass  # transport sanity (no-op request-free client)

    clients: dict[str, httpx.AsyncClient] = {}
    try:
        # Setup: register 5 students sequentially.
        for i, username in enumerate(USERS):
            client = httpx.AsyncClient(transport=transport, base_url="http://test")
            r = await client.post(
                "/api/auth/register",
                json={
                    "invite_code": f"INVITE-B2-{i}",
                    "username": username,
                    "display_name": username.title(),
                    "password": "Password1234",
                },
            )
            assert r.status_code == 200, r.text
            clients[username] = client
            csrf_by_user[username] = r.json()["csrf_token"]

        conn = connect_db(settings.db_path)
        try:
            for username, uid in conn.execute(
                "SELECT username, id FROM users WHERE username LIKE 'student%'"
            ):
                user_ids[username] = int(uid)
        finally:
            conn.close()
        assert len(user_ids) == 5

        # Phase A: concurrent per-user draft saves (3 sequential per user,
        # 5 users in parallel). Version chain 0->1->2->3 must hold exactly.
        async def draft_task(username: str):
            client = clients[username]
            csrf = csrf_by_user[username]
            seen = []
            for v in range(3):
                r = await client.put(
                    "/api/challenges/EXP04-Q02/draft",
                    headers={"X-CSRF-Token": csrf},
                    json={
                        "source_code": f"// draft {username} v{v}\n" + PRIME_C,
                        "expected_version": v,
                    },
                )
                seen.append(
                    (r.status_code, r.json().get("version") if r.status_code == 200 else r.text[:160])
                )
            return username, seen

        draft_results = await asyncio.gather(*(draft_task(u) for u in USERS))
        for username, seen in draft_results:
            assert seen == [(200, 1), (200, 2), (200, 3)], (username, seen)

        # Phase B: concurrent submits — one per student plus a same-user
        # double-submit race for student0. Busy rejections (409) are
        # acceptable for the racing duplicate; 5xx / sqlite errors are not.
        async def submit_task(username: str):
            client = clients[username]
            csrf = csrf_by_user[username]
            r = await client.post(
                "/api/challenges/EXP04-Q02/submit",
                headers={"X-CSRF-Token": csrf},
                json={"source_code": PRIME_C},
            )
            try:
                body = r.json()
            except ValueError:
                body = {}
            return username, r.status_code, body.get("attempt_no"), body.get("attempt_id"), r.text[:200]

        subs = await asyncio.gather(
            *(submit_task(u) for u in USERS + ["student0"])
        )

        for username, status_code, _no, _id, text in subs:
            assert status_code in (200, 409), (username, status_code, text)
            lowered = text.lower()
            assert "sqlite" not in lowered and "operationalerror" not in lowered, text
        successes = [(u, no, aid) for (u, sc, no, aid, _t) in subs if sc == 200]
        assert len(successes) >= 5  # at least the five non-racing submits
        assert all(no is not None for _u, no, _a in successes)

        # DB truth: per-user attempt_no contiguous 1..N, no dupes/gaps; drafts intact.
        conn = connect_db(settings.db_path)
        try:
            for username in USERS:
                uid = user_ids[username]
                rows = conn.execute(
                    "SELECT attempt_no FROM attempts WHERE user_id=? AND challenge_id=? ORDER BY attempt_no",
                    (uid, "EXP04-Q02"),
                ).fetchall()
                nos = [int(r[0]) for r in rows]
                assert nos == list(range(1, len(nos) + 1)), (username, nos)
                assert len([1 for (u, _n, _a) in successes if u == username]) == len(nos)
                draft = conn.execute(
                    "SELECT version, source_code FROM drafts WHERE user_id=? AND challenge_id=?",
                    (uid, "EXP04-Q02"),
                ).fetchone()
                assert draft is not None and int(draft[0]) == 3, (username, draft)
                assert f"draft {username} v2" in draft[1]
        finally:
            conn.close()

        # Phase C: restart persistence — fresh app on the same DB/loop
        # must still see attempts readable by their owner.
        app2 = create_app(settings)
        transport2 = httpx.ASGITransport(app=app2, raise_app_exceptions=False)
        async with httpx.AsyncClient(transport=transport2, base_url="http://test") as client2:
            r_login = await client2.post(
                "/api/auth/login",
                json={"username": "student0", "password": "Password1234"},
            )
            assert r_login.status_code == 200, r_login.text
            first_attempt_id = successes[0][2]
            r_att = await client2.get(f"/api/attempts/{first_attempt_id}")
            assert r_att.status_code == 200, r_att.text
    finally:
        for client in clients.values():
            await client.aclose()
