"""M14-B: EXP12-Q01 artifact handling through the portal API.

- Run with the reference solution on the sample input: compiled_ok,
  artifact_status=regular, artifact_preview == tests/01.files bytes.
- Run with a symlink artifact (proper POSIX feature define): compiled,
  artifact_status=not_regular_file, no /etc/passwd content anywhere.
- Submit a directory-artifact program: graded FAILED (not infra).
- Submit the reference: ACCEPTED 5/5 with full marks.
"""

from __future__ import annotations

import sys
from pathlib import Path

from fastapi.testclient import TestClient

PORTAL_DIR = Path(__file__).resolve().parents[1]
REPO_ROOT = PORTAL_DIR.parent
sys.path.insert(0, str(PORTAL_DIR))

from app.auth import hash_token  # noqa: E402
from app.config import Settings  # noqa: E402
from app.db import connect_db, immediate_tx, init_db, utc_now_iso  # noqa: E402
from app.main import create_app  # noqa: E402

BUNDLE = REPO_ROOT / "data" / "challenges" / "experiment_12" / "Q01"
REFERENCE = (BUNDLE / "reference.c").read_text()
SAMPLE_IN = (BUNDLE / "samples" / "01.in").read_text()
EXPECTED_ARTIFACT = (BUNDLE / "tests" / "01.files" / "encrypted.txt").read_text()

SYMLINK_SRC = (
    "#define _POSIX_C_SOURCE 200809L\n"
    "#include <unistd.h>\n"
    'int main(void){symlink("/etc/passwd", "encrypted.txt"); return 0;}\n'
)
DIRECTORY_SRC = (
    "#define _POSIX_C_SOURCE 200809L\n"
    "#include <sys/stat.h>\n"
    'int main(void){mkdir("encrypted.txt", 0755); return 0;}\n'
)


def test_m14b_exp12_artifact_paths(tmp_path: Path):
    settings = Settings(
        repo_root=REPO_ROOT,
        challenges_dir=REPO_ROOT / "data" / "challenges",
        worker_bin=REPO_ROOT / "build" / "labcheck_eval_worker",
        db_path=tmp_path / "m14b.db",
        cookie_secure=False,
        session_ttl_hours=24,
        exec_mode="local_dev",
        max_concurrent_exec=3,
        max_source_bytes=65536,
        max_stdin_bytes=65536,
        max_body_bytes=262144,
        enabled_challenge_ids=frozenset({"EXP12-Q01"}),
    )
    init_db(settings.db_path)
    conn = connect_db(settings.db_path)
    with immediate_tx(conn):
        conn.execute(
            """
            INSERT INTO invites(code_hash, role, cohort, max_uses, used_count, created_at)
            VALUES (?, 'student', 'FE-E-2026', 1, 0, ?)
            """,
            (hash_token("INVITE-M14B-0"), utc_now_iso()),
        )
    conn.close()

    app = create_app(settings)
    client = TestClient(app)
    r = client.post(
        "/api/auth/register",
        json={
            "invite_code": "INVITE-M14B-0",
            "username": "m14b_user",
            "display_name": "M14b User",
            "password": "Password1234",
        },
    )
    assert r.status_code == 200, r.text
    csrf = r.json()["csrf_token"]
    headers = {"X-CSRF-Token": csrf}

    # Run: reference on sample input -> regular artifact preview == expected bytes.
    r_run = client.post(
        "/api/challenges/EXP12-Q01/run",
        headers=headers,
        json={"source_code": REFERENCE, "stdin_text": SAMPLE_IN},
    )
    assert r_run.status_code == 200, r_run.text[:300]
    body = r_run.json()
    assert body["compiled_ok"] is True, body
    assert body["artifact_name"] == "encrypted.txt"
    assert body["artifact_status"] == "regular"
    assert body["artifact_preview"] == EXPECTED_ARTIFACT

    # Run: symlink artifact -> not_regular_file, no host file content leaked.
    r_sym = client.post(
        "/api/challenges/EXP12-Q01/run",
        headers=headers,
        json={"source_code": SYMLINK_SRC, "stdin_text": SAMPLE_IN},
    )
    assert r_sym.status_code == 200, r_sym.text[:300]
    body = r_sym.json()
    assert body["compiled_ok"] is True, body
    assert body["artifact_status"] == "not_regular_file"
    assert "root:" not in (body.get("artifact_preview") or "")

    # Submit: directory artifact -> graded FAILED (not infra), no hang.
    r_dir = client.post(
        "/api/challenges/EXP12-Q01/submit",
        headers=headers,
        json={"source_code": DIRECTORY_SRC},
    )
    assert r_dir.status_code == 200, r_dir.text[:300]
    body = r_dir.json()
    assert body["status"] == "FAILED" and body["passed_tests"] == 0, body["status"]

    # Submit: reference -> ACCEPTED 5/5 full marks.
    r_ref = client.post(
        "/api/challenges/EXP12-Q01/submit",
        headers=headers,
        json={"source_code": REFERENCE},
    )
    assert r_ref.status_code == 200, r_ref.text[:300]
    body = r_ref.json()
    assert body["status"] == "ACCEPTED" and body["passed_tests"] == 5
    assert body["earned_marks"] == body["max_marks"] == 10.0
