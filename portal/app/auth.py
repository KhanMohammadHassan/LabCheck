from __future__ import annotations

import hashlib
import hmac
import secrets
import sqlite3
import time
from collections import defaultdict, deque
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from typing import Deque

from argon2 import PasswordHasher
from argon2.exceptions import VerifyMismatchError
from fastapi import HTTPException, Request, Response, status

from .config import Settings
from .db import utc_now_iso


SESSION_COOKIE_NAME = "labcheck_session"
_ph = PasswordHasher()


@dataclass(frozen=True)
class AuthUser:
    id: int
    username: str
    email: str | None
    display_name: str
    roll_no: str | None
    cohort: str | None
    role: str
    is_active: bool
    csrf_token: str
    session_id: int


class SlidingRateLimiter:
    """In-memory per-key sliding-window rate limiter."""

    def __init__(self) -> None:
        self._hits: dict[str, Deque[float]] = defaultdict(deque)

    def check(self, key: str, limit: int, window_sec: int) -> None:
        now = time.monotonic()
        dq = self._hits[key]
        cutoff = now - window_sec
        while dq and dq[0] < cutoff:
            dq.popleft()
        if len(dq) >= limit:
            raise HTTPException(
                status_code=status.HTTP_429_TOO_MANY_REQUESTS,
                detail="Too many requests. Please wait a moment and try again.",
            )
        dq.append(now)
        # Opportunistic sweep so expired per-key deques don't accumulate
        # unboundedly over long uptimes (M15-B/Gemini check #3 note).
        if len(self._hits) > 4096:
            for other_key in list(self._hits):
                other = self._hits[other_key]
                while other and other[0] < cutoff:
                    other.popleft()
                if not other:
                    del self._hits[other_key]


rate_limiter = SlidingRateLimiter()


def hash_password(password: str) -> str:
    return _ph.hash(password)


def verify_password(password_hash: str, password: str) -> bool:
    try:
        return _ph.verify(password_hash, password)
    except VerifyMismatchError:
        return False


def hash_token(raw_token: str) -> str:
    return hashlib.sha256(raw_token.encode("utf-8")).hexdigest()


def create_session(
    conn: sqlite3.Connection,
    user_id: int,
    ttl_hours: int,
    user_agent: str,
) -> tuple[str, str]:
    raw_token = secrets.token_urlsafe(32)
    csrf_token = secrets.token_urlsafe(24)
    now = datetime.now(timezone.utc)
    expires = now + timedelta(hours=ttl_hours)
    ua_hash = hashlib.sha256(user_agent.encode("utf-8")).hexdigest()[:32]
    conn.execute(
        """
        INSERT INTO sessions(user_id, token_hash, csrf_token, created_at, expires_at, user_agent_hash)
        VALUES (?, ?, ?, ?, ?, ?)
        """,
        (
            user_id,
            hash_token(raw_token),
            csrf_token,
            now.strftime("%Y-%m-%dT%H:%M:%SZ"),
            expires.strftime("%Y-%m-%dT%H:%M:%SZ"),
            ua_hash,
        ),
    )
    return raw_token, csrf_token


def set_session_cookie(response: Response, raw_token: str, settings: Settings) -> None:
    response.set_cookie(
        key=SESSION_COOKIE_NAME,
        value=raw_token,
        httponly=True,
        samesite="lax",
        secure=settings.cookie_secure,
        max_age=settings.session_ttl_hours * 3600,
        path="/",
    )


def clear_session_cookie(response: Response, settings: Settings) -> None:
    response.delete_cookie(
        key=SESSION_COOKIE_NAME,
        httponly=True,
        samesite="lax",
        secure=settings.cookie_secure,
        path="/",
    )


def get_optional_user(conn: sqlite3.Connection, request: Request) -> AuthUser | None:
    raw_token = request.cookies.get(SESSION_COOKIE_NAME)
    if not raw_token:
        return None
    row = conn.execute(
        """
        SELECT s.id AS session_id, s.csrf_token, s.expires_at, s.revoked_at,
               u.id, u.username, u.email, u.display_name, u.roll_no, u.cohort, u.role, u.is_active
        FROM sessions s
        JOIN users u ON u.id = s.user_id
        WHERE s.token_hash = ?
        """,
        (hash_token(raw_token),),
    ).fetchone()
    if row is None:
        return None
    if row["revoked_at"] is not None or not bool(row["is_active"]):
        return None
    if row["expires_at"] <= utc_now_iso():
        return None
    return AuthUser(
        id=row["id"],
        username=row["username"],
        email=row["email"],
        display_name=row["display_name"],
        roll_no=row["roll_no"],
        cohort=row["cohort"],
        role=row["role"],
        is_active=bool(row["is_active"]),
        csrf_token=row["csrf_token"],
        session_id=row["session_id"],
    )


def require_user(conn: sqlite3.Connection, request: Request) -> AuthUser:
    user = get_optional_user(conn, request)
    if user is None:
        raise HTTPException(status_code=status.HTTP_401_UNAUTHORIZED, detail="Authentication required.")
    return user


def require_admin(conn: sqlite3.Connection, request: Request) -> AuthUser:
    user = require_user(conn, request)
    if user.role != "admin":
        raise HTTPException(status_code=status.HTTP_403_FORBIDDEN, detail="Administrator access required.")
    return user


def verify_csrf(user: AuthUser, request: Request, form_csrf: str | None = None) -> None:
    header_csrf = request.headers.get("X-CSRF-Token")
    candidate = header_csrf if header_csrf is not None else (form_csrf or "")
    if not candidate or not hmac.compare_digest(user.csrf_token, candidate):
        raise HTTPException(status_code=status.HTTP_403_FORBIDDEN, detail="Invalid or missing CSRF token.")
