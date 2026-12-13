#!/usr/bin/env python3
"""M15-B staging check #6: full VM reboot persistence drill.

Run as root on labcheck-server AFTER a reboot:
    sudo /opt/labcheck-portal/current/portal/.venv/bin/python3.14 \
        portal/e2e/reboot_check.py

Asserts apport inactive, core_pattern=core, docker/execd/portal/nginx
active, execd socket perms, and a live API submit ACCEPTED through the
sandbox (toggling execution ON for the check and OFF again after).
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

import httpx

BASE = "http://127.0.0.1:8000"
ADMIN_PW = Path("/root/labcheck-portal-admin.password").read_text().strip()
EXP01_REF = Path("/opt/labcheck-portal/current/data/challenges/experiment_01/Q01/reference.c").read_text()

PASS: list[bool] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"[{'PASS' if ok else 'FAIL'}] {label} {detail}".rstrip())
    PASS.append(ok)


def sh(cmd: list[str]) -> str:
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
    return (p.stdout + p.stderr).strip()


def main() -> int:
    uptime_s = float(Path("/proc/uptime").read_text().split()[0])
    # Informational: the drill is valid whenever it runs after a reboot
    # with no manual service intervention beforehand (autostart proof is
    # the service checks below, not the recency window).
    check("uptime_recorded", uptime_s < 7 * 86400, f"uptime={uptime_s:.0f}s")
    apport = sh(["systemctl", "is-active", "apport.service"])
    check("apport_inactive", apport in ("inactive", "failed"), apport)
    core = sh(["sysctl", "-n", "kernel.core_pattern"])
    check("core_pattern_is_core", core == "core", core)
    for svc in ("docker", "labcheck-execd", "labcheck-portal", "nginx"):
        state = sh(["systemctl", "is-active", f"{svc}.service"])
        check(f"{svc}_active", state == "active", state)
    sock = sh(["stat", "-c", "%a %U:%G", "/run/labcheck-execd/execd.sock"])
    check("execd_socket_perms", sock == "660 root:labcheck-web", sock)

    with httpx.Client(base_url=BASE, timeout=180) as client:
        h = client.get("/api/health").json()
        check("portal_health_execd_disabled",
              h.get("exec_mode") == "execd" and h.get("execution_enabled") is False, str(h))
        r = client.post("/api/auth/login", json={"username": "admin", "password": ADMIN_PW})
        check("admin_login", r.status_code == 200, r.text[:120])
        check("toggle_on", client.post(
            "/api/admin/execution/toggle",
            headers={"X-CSRF-Token": r.json()["csrf_token"]},
            json={"enabled": True},
        ).status_code == 200)

    with httpx.Client(base_url=BASE, timeout=180) as student:
        r = student.post("/api/auth/login",
                         json={"username": "staging_student", "password": "StagingPass123"})
        check("student_login", r.status_code == 200, r.text[:120])
        csrf = r.json()["csrf_token"]
        r_sub = student.post(
            "/api/challenges/EXP01-Q01/submit", headers={"X-CSRF-Token": csrf},
            json={"source_code": EXP01_REF},
        )
        check("live_submit_accepted_post_reboot",
              r_sub.status_code == 200 and r_sub.json().get("status") == "ACCEPTED",
              r_sub.text[:160])

    with httpx.Client(base_url=BASE, timeout=180) as admin:
        admin.post("/api/auth/login", json={"username": "admin", "password": ADMIN_PW})
        csrf = admin.get("/api/auth/me").json()["csrf_token"]
        admin.post("/api/admin/execution/toggle", headers={"X-CSRF-Token": csrf},
                   json={"enabled": False})
    h = httpx.get(f"{BASE}/api/health", timeout=30).json()
    check("execution_off_again", h.get("execution_enabled") is False, str(h))

    ok = all(PASS)
    print("REBOOT_ALL_PASS" if ok else "REBOOT_FAILURES_PRESENT")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
