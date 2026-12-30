from __future__ import annotations

import argparse
import getpass
import secrets
from pathlib import Path

from .auth import hash_password, hash_token
from .config import load_settings
from .db import backup_db, connect_db, immediate_tx, init_db, log_audit, utc_now_iso


def cmd_init_db() -> None:
    s = load_settings()
    init_db(s.db_path)
    print(f"Initialized database at {s.db_path}")


def cmd_create_admin(args: argparse.Namespace) -> None:
    s = load_settings()
    init_db(s.db_path)
    password = getpass.getpass("Admin password (min 10 chars): ")
    if len(password) < 10:
        raise SystemExit("Password must be at least 10 characters.")
    conn = connect_db(s.db_path)
    try:
        with immediate_tx(conn):
            conn.execute(
                """
                INSERT INTO users(username, email, display_name, role, password_hash, is_active, created_at)
                VALUES (?, ?, ?, 'admin', ?, 1, ?)
                """,
                (
                    args.username.strip().lower(),
                    args.email.strip().lower() if args.email else None,
                    args.display_name.strip(),
                    hash_password(password),
                    utc_now_iso(),
                ),
            )
            log_audit(conn, None, "admin_created_cli", "user", args.username)
        print(f"Created admin user '{args.username}'")
    finally:
        conn.close()


def cmd_create_invite(args: argparse.Namespace) -> None:
    s = load_settings()
    init_db(s.db_path)
    code = secrets.token_urlsafe(12)
    conn = connect_db(s.db_path)
    try:
        with immediate_tx(conn):
            conn.execute(
                """
                INSERT INTO invites(code_hash, role, cohort, max_uses, used_count, note, created_at)
                VALUES (?, ?, ?, ?, 0, ?, ?)
                """,
                (
                    hash_token(code),
                    args.role,
                    args.cohort,
                    args.max_uses,
                    args.note,
                    utc_now_iso(),
                ),
            )
        print(f"Invite code (save now, shown once): {code}")
    finally:
        conn.close()


def cmd_backup_db(args: argparse.Namespace) -> None:
    s = load_settings()
    backup_db(s.db_path, Path(args.dest))
    print(f"Backed up {s.db_path} -> {args.dest}")


def main() -> None:
    parser = argparse.ArgumentParser(prog="labcheck-portal-cli")
    sub = parser.add_subparsers(dest="cmd", required=True)

    sub.add_parser("init-db")

    p_admin = sub.add_parser("create-admin")
    p_admin.add_argument("--username", required=True)
    p_admin.add_argument("--display-name", required=True)
    p_admin.add_argument("--email", default="")

    p_inv = sub.add_parser("create-invite")
    p_inv.add_argument("--role", choices=["student", "admin"], default="student")
    p_inv.add_argument("--cohort", default=None)
    p_inv.add_argument("--max-uses", type=int, default=1)
    p_inv.add_argument("--note", default="")

    p_bak = sub.add_parser("backup-db")
    p_bak.add_argument("--dest", required=True)

    args = parser.parse_args()
    if args.cmd == "init-db":
        cmd_init_db()
    elif args.cmd == "create-admin":
        cmd_create_admin(args)
    elif args.cmd == "create-invite":
        cmd_create_invite(args)
    elif args.cmd == "backup-db":
        cmd_backup_db(args)


if __name__ == "__main__":
    main()
