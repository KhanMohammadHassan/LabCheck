"""M14-C admin/security boundary suite (ChatGPT F10/F11/F12, Gemini B3-xss).

Covers: student 403 on every /api/admin/* route, invite lifecycle
(batch quota, expiry, revocation), disable-user session revocation +
login block, kill-switch persistence across app restart, CSRF on
run/submit, login + execution rate limits, cross-user draft/attempt
isolation, and XSS-safe transport (payloads returned as inert JSON
strings; frontend sink audit asserts no innerHTML in workspace.js —
all rendering goes through textContent/createElement).
"""

from __future__ import annotations

import sys
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

PORTAL_DIR = Path(__file__).resolve().parents[1]
REPO_ROOT = PORTAL_DIR.parent
sys.path.insert(0, str(PORTAL_DIR))

from app import auth as _auth  # noqa: E402
from app.auth import hash_password, hash_token  # noqa: E402
from app.config import Settings  # noqa: E402
from app.db import connect_db, immediate_tx, init_db, utc_now_iso  # noqa: E402
from app.main import create_app  # noqa: E402


@pytest.fixture(autouse=True)
def _reset_rate_limiter():
    _auth.rate_limiter._hits.clear()
    yield
    _auth.rate_limiter._hits.clear()


def _settings(tmp_path: Path) -> Settings:
    return Settings(
        repo_root=REPO_ROOT,
        challenges_dir=REPO_ROOT / "data" / "challenges",
        worker_bin=REPO_ROOT / "build" / "labcheck_eval_worker",
        db_path=tmp_path / "m14c.db",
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
        conn.execute(
            """
            INSERT INTO invites(code_hash, role, cohort, max_uses, used_count, created_at)
            VALUES (?, 'student', 'FE-E-2026', 1, 0, ?)
            """,
            (hash_token("INVITE-M14C-STUDENT"), utc_now_iso()),
        )
    conn.close()


def test_m14c_admin_security_boundaries(tmp_path: Path):
    settings = _settings(tmp_path)
    _seed(settings.db_path)
    app = create_app(settings)

    student = TestClient(app)
    r = student.post(
        "/api/auth/register",
        json={
            "invite_code": "INVITE-M14C-STUDENT",
            "username": "stud1",
            "display_name": "Stud One",
            "password": "Password1234",
        },
    )
    assert r.status_code == 200, r.text
    csrf_s = r.json()["csrf_token"]

    conn = connect_db(settings.db_path)
    student_id = conn.execute("SELECT id FROM users WHERE username='stud1'").fetchone()[0]
    conn.close()

    # Student is forbidden from every admin surface (API + page).
    assert student.get("/api/admin/overview").status_code == 403
    assert student.post(
        "/api/admin/invites", headers={"X-CSRF-Token": csrf_s},
        json={"role": "student", "max_uses": 1},
    ).status_code == 403
    assert student.post(
        f"/api/admin/users/{student_id}/toggle-active",
        headers={"X-CSRF-Token": csrf_s},
    ).status_code == 403
    assert student.post(
        "/api/admin/execution/toggle", headers={"X-CSRF-Token": csrf_s},
        json={"enabled": False},
    ).status_code == 403
    assert student.get("/admin", follow_redirects=False).status_code == 403

    # Admin login.
    admin = TestClient(app)
    r_adm = admin.post(
        "/api/auth/login",
        json={"username": "instructor", "password": "AdminPass12345"},
    )
    assert r_adm.status_code == 200, r_adm.text
    csrf_a = r_adm.json()["csrf_token"]
    ah = {"X-CSRF-Token": csrf_a}

    # Batch invite quota: max_uses=2 -> two registrations, third rejected.
    r_inv = admin.post(
        "/api/admin/invites", headers=ah,
        json={"role": "student", "cohort": "FE-X", "max_uses": 2, "note": "batch"},
    )
    assert r_inv.status_code == 200, r_inv.text
    batch_code = r_inv.json()["invite_code"]
    for uname in ("batch1", "batch2"):
        c = TestClient(app)
        rr = c.post(
            "/api/auth/register",
            json={"invite_code": batch_code, "username": uname,
                  "display_name": uname, "password": "Password1234"},
        )
        assert rr.status_code == 200, (uname, rr.text)
    c3 = TestClient(app)
    r3 = c3.post(
        "/api/auth/register",
        json={"invite_code": batch_code, "username": "batch3",
              "display_name": "batch3", "password": "Password1234"},
        )
    assert r3.status_code == 400

    # Expired + revoked invites rejected.
    conn = connect_db(settings.db_path)
    with immediate_tx(conn):
        conn.execute(
            "INSERT INTO invites(code_hash, role, max_uses, used_count, expires_at, created_at) VALUES (?, 'student', 1, 0, ?, ?)",
            (hash_token("EXPIRED-CODE"), "2000-01-01T00:00:00Z", utc_now_iso()),
        )
        conn.execute(
            "INSERT INTO invites(code_hash, role, max_uses, used_count, revoked_at, created_at) VALUES (?, 'student', 1, 0, ?, ?)",
            (hash_token("REVOKED-CODE"), utc_now_iso(), utc_now_iso()),
        )
    conn.close()
    for code, uname in (("EXPIRED-CODE", "expireduser"), ("REVOKED-CODE", "revokeduser")):
        cx = TestClient(app)
        rx = cx.post(
            "/api/auth/register",
            json={"invite_code": code, "username": uname,
                  "display_name": uname, "password": "Password1234"},
        )
        assert rx.status_code == 400, (code, rx.status_code)

    # CSRF required on run/submit.
    assert student.post(
        "/api/challenges/EXP01-Q01/run",
        json={"source_code": "int main(void){return 0;}", "stdin_text": ""},
    ).status_code == 403
    assert student.post(
        "/api/challenges/EXP01-Q01/submit",
        json={"source_code": "int main(void){return 0;}"},
    ).status_code == 403

    # Kill-switch persists across app restart (same DB, new app instance).
    assert admin.post(
        "/api/admin/execution/toggle", headers=ah, json={"enabled": False}
    ).status_code == 200
    assert student.post(
        "/api/challenges/EXP01-Q01/run", headers={"X-CSRF-Token": csrf_s},
        json={"source_code": "int main(void){return 0;}", "stdin_text": ""},
    ).status_code == 503
    app2 = create_app(settings)
    student2 = TestClient(app2)
    r_login2 = student2.post(
        "/api/auth/login",
        json={"username": "stud1", "password": "Password1234"},
    )
    assert r_login2.status_code == 200, r_login2.text
    csrf_s2 = r_login2.json()["csrf_token"]
    assert student2.post(
        "/api/challenges/EXP01-Q01/run", headers={"X-CSRF-Token": csrf_s2},
        json={"source_code": "int main(void){return 0;}", "stdin_text": ""},
    ).status_code == 503  # still disabled after restart
    admin2 = TestClient(app2)
    r_adm2 = admin2.post(
        "/api/auth/login",
        json={"username": "instructor", "password": "AdminPass12345"},
    )
    assert r_adm2.status_code == 200
    assert admin2.post(
        "/api/admin/execution/toggle",
        headers={"X-CSRF-Token": r_adm2.json()["csrf_token"]},
        json={"enabled": True},
    ).status_code == 200

    # Draft isolation: stud1 saves a marker draft; batch1 must not see it.
    r_draft = student2.put(
        "/api/challenges/EXP04-Q02/draft", headers={"X-CSRF-Token": csrf_s2},
        json={"source_code": "// STUDENT1-SECRET-MARKER\nint main(void){return 0;}", "expected_version": 0},
    )
    assert r_draft.status_code == 200, r_draft.text
    batch1 = TestClient(app2)
    r_b1 = batch1.post(
        "/api/auth/login",
        json={"username": "batch1", "password": "Password1234"},
    )
    assert r_b1.status_code == 200, r_b1.text
    r_view = batch1.get("/api/challenges/EXP04-Q02")
    assert r_view.status_code == 200
    assert "STUDENT1-SECRET-MARKER" not in r_view.json()["draft"]["source_code"]
    r_hist = batch1.get("/api/challenges/EXP04-Q02/attempts")
    assert r_hist.status_code == 200 and r_hist.json()["attempts"] == []

    # XSS payload is transported as inert JSON text (frontend renders via
    # textContent; static audit below guards the sink itself).
    r_xss = student2.post(
        "/api/challenges/EXP01-Q01/run", headers={"X-CSRF-Token": csrf_s2},
        json={
            "source_code": '#include <stdio.h>\nint main(void){printf("<script>alert(1)</script>"); return 0;}\n',
            "stdin_text": "",
        },
    )
    assert r_xss.status_code == 200, r_xss.text[:200]
    assert "<script>alert(1)</script>" in r_xss.json()["stdout"]
    workspace_js = (PORTAL_DIR / "app" / "static" / "workspace.js").read_text()
    assert "innerHTML" not in workspace_js and "insertAdjacentHTML" not in workspace_js

    # Disable: existing session revoked immediately, login blocked (403),
    # then re-enable restores login.
    assert student2.get("/api/auth/me").status_code == 200
    assert admin2.post(
        f"/api/admin/users/{student_id}/toggle-active",
        headers={"X-CSRF-Token": r_adm2.json()["csrf_token"]},
    ).json()["is_active"] is False
    assert student2.get("/api/auth/me").status_code == 401
    disabled_login = TestClient(app2)
    r_dis = disabled_login.post(
        "/api/auth/login",
        json={"username": "stud1", "password": "Password1234"},
    )
    assert r_dis.status_code == 403, r_dis.text[:200]
    assert admin2.post(
        f"/api/admin/users/{student_id}/toggle-active",
        headers={"X-CSRF-Token": r_adm2.json()["csrf_token"]},
    ).json()["is_active"] is True

    # Login rate limit: repeated failures trip 429 without 5xx.
    statuses = []
    for _ in range(18):
        c = TestClient(app2)
        rr = c.post(
            "/api/auth/login",
            json={"username": "instructor", "password": "WrongPass9999"},
        )
        statuses.append(rr.status_code)
    assert 429 in statuses, statuses
    assert all(s in (401, 429) for s in statuses), statuses

    # Execution rate limit: repeated submits trip 429 without 5xx.
    # (Fresh login: the disable above revoked stud1's earlier sessions.
    # Clear the limiter first — the login-rate loop above exhausted the
    # per-IP login window; this simulates window expiry between phases.)
    _auth.rate_limiter._hits.clear()
    r_relogin = disabled_login.post(
        "/api/auth/login",
        json={"username": "stud1", "password": "Password1234"},
    )
    assert r_relogin.status_code == 200, r_relogin.text[:200]
    csrf_exec = r_relogin.json()["csrf_token"]
    exec_statuses = []
    for _ in range(15):
        rr = disabled_login.post(
            "/api/challenges/EXP01-Q01/submit", headers={"X-CSRF-Token": csrf_exec},
            json={"source_code": "int main(void){return 0;}"},
        )
        exec_statuses.append(rr.status_code)
        if rr.status_code == 429:
            break
    assert 429 in exec_statuses, exec_statuses


def test_m15b_proxy_ip_rate_limit_buckets(tmp_path: Path):
    """Staging check #1: per-IP buckets keyed by nginx-overwritten
    X-Real-IP behind loopback; spoofed headers from untrusted peers ignored."""
    from types import SimpleNamespace

    from app.main import _client_ip

    def stub(peer: str, headers: dict):
        return SimpleNamespace(client=SimpleNamespace(host=peer), headers=headers)

    # Loopback peer (nginx) + X-Real-IP -> header wins (per-client bucket).
    assert _client_ip(stub("127.0.0.1", {"x-real-ip": "203.0.113.1"})) == "203.0.113.1"
    # Non-loopback peer + spoofed header -> header ignored.
    assert _client_ip(stub("203.0.113.9", {"x-real-ip": "1.2.3.4"})) == "203.0.113.9"
    # Loopback without header -> peer.
    assert _client_ip(stub("127.0.0.1", {})) == "127.0.0.1"

    settings = _settings(tmp_path)
    _seed(settings.db_path)
    app = create_app(settings)
    client = TestClient(app, raise_server_exceptions=False)

    statuses = []
    for i in range(17):
        r = client.post(
            "/api/auth/login",
            headers={"X-Real-IP": "203.0.113.1"},
            json={"username": f"ghost{i}", "password": "WrongPass9999"},
        )
        statuses.append(r.status_code)
    assert 429 in statuses, statuses
    # A different real IP (forwarded by nginx) has its own bucket: no 429 yet.
    r_other = client.post(
        "/api/auth/login",
        headers={"X-Real-IP": "203.0.113.2"},
        json={"username": "ghost-other", "password": "WrongPass9999"},
    )
    assert r_other.status_code == 401, r_other.status_code

    # Limiter memory pruning: expired keys swept once the map grows large.
    lim = _auth.SlidingRateLimiter()
    for i in range(5000):
        lim._hits[f"old{i}"].append(0.0)  # long expired vs monotonic clock
    lim.check("fresh-key", limit=10, window_sec=60)
    assert len(lim._hits) < 100, len(lim._hits)
