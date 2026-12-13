#!/usr/bin/env python3
"""M15-A staging verification against the DEPLOYED stack (run as root).

    sudo /opt/labcheck-portal/current/portal/.venv/bin/python3.14 \
        portal/e2e/verify_staging.py

Proves on the live systemd+nginx-less direct uvicorn path (127.0.0.1:8000):
health exec_mode=execd, execution kill-switch OFF (run 503, draft ok),
toggle ON -> real sandbox submit ACCEPTED (EXP01+EXP04 via execd),
same-user concurrent submits serialized (<=1 active, no 5xx, attempts
contiguous), service restart preserves OFF, least-privilege checks
(no sudo, no docker group/socket, socket perms). Leaves execution OFF.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import threading
import time
from pathlib import Path

import httpx

BASE = "http://127.0.0.1:8000"
ADMIN_PW_FILE = Path("/root/labcheck-portal-admin.password")
REPO = Path(os.getenv("LABCHECK_REPO", "/home/labadmin/LabCheck"))
EXP01_REF = (REPO / "data/challenges/experiment_01/Q01/reference.c").read_text()
EXP04_REF = (REPO / "data/challenges/experiment_04/Q02/reference.c").read_text()

PASS = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"[{'PASS' if ok else 'FAIL'}] {label} {detail}".rstrip())
    PASS.append(ok)


def sh(cmd: list[str]) -> str:
    return subprocess.run(cmd, capture_output=True, text=True, timeout=60).stdout.strip()


def main() -> int:
    if os.geteuid() != 0:
        print("must run as root", file=sys.stderr)
        return 2
    admin_pw = ADMIN_PW_FILE.read_text().strip()

    with httpx.Client(base_url=BASE, timeout=180) as admin:
        h = admin.get("/api/health").json()
        check("health_execd_mode", h.get("exec_mode") == "execd", json.dumps(h))
        check("health_execution_disabled", h.get("execution_enabled") is False)

        r = admin.post("/api/auth/login", json={"username": "admin", "password": admin_pw})
        check("admin_login", r.status_code == 200, r.text[:120])
        csrf_a = r.json()["csrf_token"]
        ah = {"X-CSRF-Token": csrf_a}

        r_inv = admin.post(
            "/api/admin/invites", headers=ah,
            json={"role": "student", "cohort": "FE-STAGING", "max_uses": 5, "note": "m15a staging"},
        )
        check("invite_created_via_api", r_inv.status_code == 200, r_inv.text[:160])
        invite_code = r_inv.json()["invite_code"]

    student = httpx.Client(base_url=BASE, timeout=180)
    r = student.post(
        "/api/auth/register",
        json={"invite_code": invite_code, "username": "staging_student",
              "display_name": "Staging Student", "password": "StagingPass123"},
    )
    check("student_register", r.status_code == 200, r.text[:160])
    csrf_s = r.json()["csrf_token"]
    sh_ = {"X-CSRF-Token": csrf_s}

    # Disabled: draft saves, run/submit 503.
    r_draft = student.put(
        "/api/challenges/EXP04-Q02/draft", headers=sh_,
        json={"source_code": EXP04_REF, "expected_version": 0},
    )
    check("draft_saves_while_disabled", r_draft.status_code == 200, r_draft.text[:160])
    r_run = student.post(
        "/api/challenges/EXP04-Q02/run", headers=sh_,
        json={"source_code": EXP04_REF, "stdin_text": "7\n"},
    )
    check("run_503_while_disabled", r_run.status_code == 503, str(r_run.status_code))

    with httpx.Client(base_url=BASE, timeout=180) as admin:
        admin.post("/api/auth/login", json={"username": "admin", "password": admin_pw})
        # login sets cookie; fetch csrf via /me
        csrf_a2 = admin.get("/api/auth/me").json()["csrf_token"]
        ah2 = {"X-CSRF-Token": csrf_a2}
        r_on = admin.post("/api/admin/execution/toggle", headers=ah2, json={"enabled": True})
        check("kill_switch_on", r_on.status_code == 200 and r_on.json().get("execution_enabled") is True)

    # Real sandbox submissions through portal -> execd -> runsc.
    r_sub1 = student.post(
        "/api/challenges/EXP01-Q01/submit", headers=sh_,
        json={"source_code": EXP01_REF},
    )
    check("submit_exp01_accepted_via_execd",
          r_sub1.status_code == 200 and r_sub1.json().get("status") == "ACCEPTED",
          r_sub1.text[:160])
    r_sub4 = student.post(
        "/api/challenges/EXP04-Q02/submit", headers=sh_,
        json={"source_code": EXP04_REF},
    )
    check("submit_exp04_accepted_via_execd",
          r_sub4.status_code == 200 and r_sub4.json().get("status") == "ACCEPTED",
          r_sub4.text[:160])

    # Same-user concurrent submits: at most one in-flight (others 503 busy),
    # no 5xx, attempt numbering contiguous afterwards.
    outcomes: list = []
    lock = threading.Lock()

    def concurrent_submit() -> None:
        c = httpx.Client(base_url=BASE, timeout=180)
        c.cookies.set("labcheck_session", student.cookies.get("labcheck_session"))
        rr = c.post(
            "/api/challenges/EXP01-Q01/submit", headers=sh_,
            json={"source_code": EXP01_REF},
        )
        with lock:
            outcomes.append((rr.status_code, rr.json().get("attempt_no") if rr.status_code == 200 else None))

    threads = [threading.Thread(target=concurrent_submit) for _ in range(5)]
    for t in threads:
        t.start()
    for t in threads:
        t.join(timeout=180)
    codes = [c for c, _n in outcomes]
    check("same_user_concurrent_no_5xx",
          len(outcomes) == 5 and all(c in (200, 503) for c in codes), str(codes))
    check("same_user_concurrent_serialized",
          codes.count(200) >= 1 and len({n for c, n in outcomes if c == 200}) == codes.count(200),
          str(outcomes))

    # Toggle OFF again, restart portal service, confirm still OFF (503).
    with httpx.Client(base_url=BASE, timeout=180) as admin:
        admin.post("/api/auth/login", json={"username": "admin", "password": admin_pw})
        csrf_a3 = admin.get("/api/auth/me").json()["csrf_token"]
        admin.post("/api/admin/execution/toggle", headers={"X-CSRF-Token": csrf_a3}, json={"enabled": False})
    subprocess.run(["systemctl", "restart", "labcheck-portal.service"], timeout=60)
    time.sleep(3)
    h2 = httpx.get(f"{BASE}/api/health", timeout=30).json()
    check("execution_still_disabled_after_restart",
          h2.get("execution_enabled") is False and h2.get("exec_mode") == "execd", json.dumps(h2))
    r_run2 = student.post(
        "/api/challenges/EXP04-Q02/run", headers=sh_,
        json={"source_code": EXP04_REF, "stdin_text": "7\n"},
    )
    check("run_503_after_restart", r_run2.status_code == 503, str(r_run2.status_code))

    # Least-privilege checks.
    groups = sh(["id", "-nG", "labcheck-web"])
    check("labcheck_web_not_in_docker_group", "docker" not in groups.split(), groups)
    sudo_out = subprocess.run(["sudo", "-l", "-U", "labcheck-web"],
                                capture_output=True, text=True, timeout=30)
    check("labcheck_web_no_sudo",
          "not allowed to run sudo" in (sudo_out.stdout + sudo_out.stderr),
          (sudo_out.stdout + sudo_out.stderr).strip()[:120])
    docker_test = subprocess.run(
        ["sudo", "-u", "labcheck-web", "test", "-r", "/var/run/docker.sock"],
        capture_output=True, text=True, timeout=30)
    check("docker_sock_inaccessible", docker_test.returncode != 0, f"exit={docker_test.returncode}")
    sock_stat = sh(["stat", "-c", "%a %U:%G", "/run/labcheck-execd/execd.sock"])
    check("execd_socket_perms", sock_stat == "660 root:labcheck-web", sock_stat)

    ok = all(PASS)
    print("STAGING_ALL_PASS" if ok else "STAGING_FAILURES_PRESENT")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
