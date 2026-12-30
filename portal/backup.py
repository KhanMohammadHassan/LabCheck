#!/usr/bin/env python3
"""Online SQLite backup + retention pruning (M15-B staging check #5).

Usage (as labcheck-web via systemd timer, or manually):
    python3.14 portal/backup.py [--keep-days 14]

Writes labcheck-YYYYmmddHHMMSS.db into $LABCHECK_BACKUP_DIR
(default /var/lib/labcheck-portal/backups) using the SQLite online
backup API, verifies integrity_check, then prunes backups older than
--keep-days (default 14) so the root volume cannot fill.
"""

from __future__ import annotations

import argparse
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from app.config import load_settings  # noqa: E402
from app.db import backup_db, connect_db  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(prog="labcheck-backup")
    parser.add_argument("--keep-days", type=int, default=14)
    args = parser.parse_args()

    settings = load_settings()
    backup_dir = Path(os.getenv("LABCHECK_BACKUP_DIR", "/var/lib/labcheck-portal/backups"))
    backup_dir.mkdir(parents=True, exist_ok=True)
    dest = backup_dir / time.strftime("labcheck-%Y%m%d%H%M%S.db")
    backup_db(settings.db_path, dest)

    conn = connect_db(dest)
    try:
        integrity = conn.execute("PRAGMA integrity_check").fetchone()[0]
        counts = {
            "users": conn.execute("SELECT COUNT(*) FROM users").fetchone()[0],
            "attempts": conn.execute("SELECT COUNT(*) FROM attempts").fetchone()[0],
        }
    finally:
        conn.close()
    if integrity != "ok":
        print(f"backup integrity FAILED: {integrity} ({dest})", file=sys.stderr)
        return 1

    cutoff = time.time() - args.keep_days * 86400
    pruned = 0
    for old in backup_dir.glob("labcheck-*.db"):
        if old != dest and old.stat().st_mtime < cutoff:
            old.unlink()
            pruned += 1
    print(f"backup ok: {dest} integrity=ok counts={counts} pruned={pruned}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
