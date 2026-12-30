from __future__ import annotations

import sys
from pathlib import Path

from fastapi.testclient import TestClient

PORTAL_DIR = Path(__file__).resolve().parents[1]
REPO_ROOT = PORTAL_DIR.parent
sys.path.insert(0, str(PORTAL_DIR))

from app.auth import hash_password, hash_token  # noqa: E402
from app.config import Settings  # noqa: E402
from app.db import backup_db, connect_db, immediate_tx, init_db, utc_now_iso  # noqa: E402
from app.main import create_app  # noqa: E402


def _make_settings(tmp_path: Path, exec_mode: str = "local_dev") -> Settings:
    return Settings(
        repo_root=REPO_ROOT,
        challenges_dir=REPO_ROOT / "data" / "challenges",
        worker_bin=REPO_ROOT / "build" / "labcheck_eval_worker",
        db_path=tmp_path / "test.db",
        cookie_secure=False,
        session_ttl_hours=24,
        exec_mode=exec_mode,
        max_concurrent_exec=3,
        max_source_bytes=65536,
        max_stdin_bytes=65536,
        max_body_bytes=262144,
        enabled_challenge_ids=frozenset({"EXP01-Q01", "EXP04-Q02"}),
    )


def _seed_admin_and_invites(db_path: Path) -> tuple[str, str]:
    init_db(db_path)
    conn = connect_db(db_path)
    inv_a = "INVITE-STUDENT-A"
    inv_b = "INVITE-STUDENT-B"
    with immediate_tx(conn):
        conn.execute(
            """
            INSERT INTO users(username, email, display_name, role, password_hash, is_active, created_at)
            VALUES ('instructor', 'inst@example.com', 'Instructor', 'admin', ?, 1, ?)
            """,
            (hash_password("AdminPass12345"), utc_now_iso()),
        )
        for code in (inv_a, inv_b):
            conn.execute(
                """
                INSERT INTO invites(code_hash, role, cohort, max_uses, used_count, created_at)
                VALUES (?, 'student', 'FE-E-2026', 1, 0, ?)
                """,
                (hash_token(code), utc_now_iso()),
            )
    conn.close()
    return inv_a, inv_b


def test_slice1_auth_csrf_isolation_and_eval_flow(tmp_path: Path):
    settings = _make_settings(tmp_path, exec_mode="local_dev")
    inv_a, inv_b = _seed_admin_and_invites(settings.db_path)
    app = create_app(settings)

    client_a = TestClient(app)
    client_b = TestClient(app)
    admin_client = TestClient(app)

    # 1. Invalid invite rejected
    r_bad_inv = client_a.post(
        "/api/auth/register",
        json={
            "invite_code": "WRONG-INVITE",
            "username": "alice01",
            "display_name": "Alice",
            "password": "Password1234",
        },
    )
    assert r_bad_inv.status_code == 400

    # 2. Valid invite registration for Alice & Bob
    r_reg_a = client_a.post(
        "/api/auth/register",
        json={
            "invite_code": inv_a,
            "username": "alice01",
            "display_name": "Alice",
            "roll_no": "01",
            "password": "Password1234",
        },
    )
    assert r_reg_a.status_code == 200
    csrf_a = r_reg_a.json()["csrf_token"]

    # Single-use invite exhausted
    r_reuse = client_b.post(
        "/api/auth/register",
        json={
            "invite_code": inv_a,
            "username": "bob02",
            "display_name": "Bob",
            "password": "Password1234",
        },
    )
    assert r_reuse.status_code == 400

    r_reg_b = client_b.post(
        "/api/auth/register",
        json={
            "invite_code": inv_b,
            "username": "bob02",
            "display_name": "Bob",
            "password": "Password1234",
        },
    )
    assert r_reg_b.status_code == 200
    csrf_b = r_reg_b.json()["csrf_token"]

    # 2b. Open registration (since 2026-12-30): no invite_code required.
    client_c = TestClient(app)
    r_open = client_c.post(
        "/api/auth/register",
        json={
            "username": "carol03",
            "display_name": "Carol",
            "password": "Password1234",
        },
    )
    assert r_open.status_code == 200
    assert r_open.json()["role"] == "student"

    # 3. Student cannot access admin endpoints
    assert client_a.get("/api/admin/overview").status_code == 403

    # 4. Hidden reference/tests never leaked in challenge API
    r_ch = client_a.get("/api/challenges/EXP04-Q02")
    assert r_ch.status_code == 200
    body_txt = r_ch.text
    assert "reference.c" not in body_txt
    assert "tests/01.out" not in body_txt

    # 5. CSRF required on draft save & conflict detection works
    assert (
        client_a.put(
            "/api/challenges/EXP04-Q02/draft",
            json={"source_code": "int main(void){return 0;}", "expected_version": 0},
        ).status_code
        == 403
    )
    r_d1 = client_a.put(
        "/api/challenges/EXP04-Q02/draft",
        headers={"X-CSRF-Token": csrf_a},
        json={"source_code": "int main(void){return 0;}", "expected_version": 0},
    )
    assert r_d1.status_code == 200
    assert r_d1.json()["version"] == 1

    # Stale expected_version returns 409
    r_d_stale = client_a.put(
        "/api/challenges/EXP04-Q02/draft",
        headers={"X-CSRF-Token": csrf_a},
        json={"source_code": "stale", "expected_version": 0},
    )
    assert r_d_stale.status_code == 409

    # 6. Run with compile error returns beginner hints + raw diagnostics
    r_run_err = client_a.post(
        "/api/challenges/EXP04-Q02/run",
        headers={"X-CSRF-Token": csrf_a},
        json={"source_code": "int main(void){ return 0 }", "stdin_text": "7\n"},
    )
    assert r_run_err.status_code == 200
    assert r_run_err.json()["compiled_ok"] is False
    assert r_run_err.json()["hints"]

    # 7. Submit valid prime checker for EXP04-Q02 -> ACCEPTED 8/8, 10/10
    prime_c = (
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
    r_sub = client_a.post(
        "/api/challenges/EXP04-Q02/submit",
        headers={"X-CSRF-Token": csrf_a},
        json={"source_code": prime_c},
    )
    assert r_sub.status_code == 200
    sub_data = r_sub.json()
    assert sub_data["status"] == "ACCEPTED"
    assert sub_data["passed_tests"] == 8
    assert sub_data["earned_marks"] == 10.0
    attempt_id = sub_data["attempt_id"]

    # 8. Cross-user isolation: Bob cannot read Alice's attempt
    assert client_b.get(f"/api/attempts/{attempt_id}").status_code == 403
    assert client_a.get(f"/api/attempts/{attempt_id}").status_code == 200

    # 9. Admin login + kill-switch + disable user + backup
    r_adm = admin_client.post(
        "/api/auth/login",
        json={"username": "instructor", "password": "AdminPass12345"},
    )
    assert r_adm.status_code == 200
    csrf_adm = r_adm.json()["csrf_token"]

    r_kill = admin_client.post(
        "/api/admin/execution/toggle",
        headers={"X-CSRF-Token": csrf_adm},
        json={"enabled": False},
    )
    assert r_kill.status_code == 200

    # Execution blocked, drafting still works
    assert (
        client_b.post(
            "/api/challenges/EXP01-Q01/run",
            headers={"X-CSRF-Token": csrf_b},
            json={"source_code": "int main(void){return 0;}", "stdin_text": ""},
        ).status_code
        == 503
    )
    assert (
        client_b.put(
            "/api/challenges/EXP01-Q01/draft",
            headers={"X-CSRF-Token": csrf_b},
            json={"source_code": "int main(void){return 0;}", "expected_version": 0},
        ).status_code
        == 200
    )

    # Logout revokes session
    assert client_a.post("/api/auth/logout", headers={"X-CSRF-Token": csrf_a}).status_code == 200
    assert client_a.get("/api/auth/me").status_code == 401

    # DB backup succeeds
    bak = tmp_path / "backup.db"
    backup_db(settings.db_path, bak)
    assert bak.exists() and bak.stat().st_size > 0
