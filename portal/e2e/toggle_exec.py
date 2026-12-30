#!/usr/bin/env python3
"""Toggle the production execution kill-switch via the admin API.

Usage (root, on labcheck-server):
    sudo /opt/labcheck-portal/current/portal/.venv/bin/python3.14 \
        portal/e2e/toggle_exec.py on|off

Idempotent: reads /api/health first and only toggles when needed.
Leaves a one-line STATE= result for shell chaining.
"""

from __future__ import annotations

import sys
from pathlib import Path

import httpx

BASE = "http://127.0.0.1:8000"
PW_FILE = Path("/root/labcheck-portal-admin.password")


def main() -> int:
    want = sys.argv[1] if len(sys.argv) > 1 else ""
    if want == "invite":
        password = PW_FILE.read_text().strip()
        with httpx.Client(base_url=BASE, timeout=60) as client:
            r = client.post("/api/auth/login", json={"username": "admin", "password": password})
            if r.status_code != 200:
                print(f"admin login failed: {r.status_code}", file=sys.stderr)
                return 1
            csrf = r.json()["csrf_token"]
            # Session cookie is Secure (M15-B); httpx won't echo it over
            # plain http://127.0.0.1 — send it explicitly.
            sess = r.headers.get("set-cookie", "").split(";")[0]
            r = client.post("/api/admin/invites",
                            headers={"X-CSRF-Token": csrf, "Cookie": sess},
                            json={"role": "student", "cohort": "FE-E2E", "max_uses": 1, "note": "m15b staging journey"})
            if r.status_code != 200:
                print(f"invite failed: {r.status_code} {r.text[:120]}", file=sys.stderr)
                return 1
            print(f"INVITE_CODE={r.json()['invite_code']}")
        return 0
    if want not in ("on", "off"):
        print("usage: toggle_exec.py on|off|invite", file=sys.stderr)
        return 2
    enabled = want == "on"
    password = PW_FILE.read_text().strip()
    with httpx.Client(base_url=BASE, timeout=60) as client:
        health = client.get("/api/health").json()
        if health.get("execution_enabled") is enabled:
            print(f"STATE={'enabled' if enabled else 'disabled'} (unchanged)")
            return 0
        r = client.post("/api/auth/login", json={"username": "admin", "password": password})
        if r.status_code != 200:
            print(f"admin login failed: {r.status_code} {r.text[:120]}", file=sys.stderr)
            return 1
        csrf = r.json()["csrf_token"]
        sess = r.headers.get("set-cookie", "").split(";")[0]
        r = client.post("/api/admin/execution/toggle",
                        headers={"X-CSRF-Token": csrf, "Cookie": sess},
                        json={"enabled": enabled})
        if r.status_code != 200:
            print(f"toggle failed: {r.status_code} {r.text[:120]}", file=sys.stderr)
            return 1
        after = client.get("/api/health").json()
        print(f"STATE={'enabled' if after.get('execution_enabled') else 'disabled'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
