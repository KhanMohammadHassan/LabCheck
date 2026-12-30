from __future__ import annotations

import secrets
import sqlite3
from pathlib import Path
from typing import Any

from fastapi import Depends, FastAPI, HTTPException, Request, Response, status
from fastapi.responses import HTMLResponse, JSONResponse, RedirectResponse
from fastapi.staticfiles import StaticFiles
from fastapi.templating import Jinja2Templates
from pydantic import BaseModel, Field

from .auth import (
    AuthUser,
    clear_session_cookie,
    create_session,
    get_optional_user,
    hash_password,
    hash_token,
    rate_limiter,
    require_admin,
    require_user,
    set_session_cookie,
    verify_csrf,
    verify_password,
)
from .challenges import ChallengePublic, load_public_challenges
from .config import Settings, load_settings
from .db import connect_db, immediate_tx, init_db, log_audit, utc_now_iso
from .hints import extract_beginner_hints
from .worker_client import ExecutionUnavailableError, WorkerClient


STATIC_DIR = Path(__file__).resolve().parent / "static"
TEMPLATES_DIR = Path(__file__).resolve().parent / "templates"


class RegisterRequest(BaseModel):
    # Optional since 2026-12-30: registration is open; a code supplied
    # by older clients is still validated/consumed (see register endpoint).
    invite_code: str | None = Field(default=None, max_length=128)
    username: str = Field(min_length=3, max_length=40, pattern=r"^[a-zA-Z0-9_.-]+$")
    email: str | None = Field(default=None, max_length=120)
    display_name: str = Field(min_length=1, max_length=80)
    roll_no: str | None = Field(default=None, max_length=32)
    password: str = Field(min_length=10, max_length=128)


class LoginRequest(BaseModel):
    username: str = Field(min_length=1, max_length=120)
    password: str = Field(min_length=1, max_length=128)


class DraftSaveRequest(BaseModel):
    source_code: str = Field(max_length=65536)
    expected_version: int | None = None


class RunRequest(BaseModel):
    source_code: str = Field(min_length=1, max_length=65536)
    stdin_text: str = Field(default="", max_length=65536)


class SubmitRequest(BaseModel):
    source_code: str = Field(min_length=1, max_length=65536)


class InviteCreateRequest(BaseModel):
    role: str = Field(default="student", pattern=r"^(student|admin)$")
    cohort: str | None = Field(default=None, max_length=64)
    max_uses: int = Field(default=1, ge=1, le=500)
    expires_hours: int | None = Field(default=168, ge=1, le=8760)
    note: str = Field(default="", max_length=160)


class ExecutionToggleRequest(BaseModel):
    enabled: bool


def _client_ip(request: Request) -> str:
    peer = request.client.host if request.client else "unknown"
    # Behind nginx the direct peer is always loopback (uvicorn binds
    # 127.0.0.1 only in production), and nginx OVERWRITES X-Real-IP from
    # $remote_addr, so it is trustworthy from loopback peers only. Never
    # trust it from a non-loopback peer: direct callers could spoof it to
    # evade per-IP rate-limit buckets (Gemini M15-B staging check #1).
    # "testclient" is Starlette's TestClient peer in unit tests.
    if peer in ("127.0.0.1", "::1", "testclient"):
        forwarded = (request.headers.get("x-real-ip") or "").strip()
        if forwarded:
            return forwarded
    return peer


def _is_execution_enabled(conn: sqlite3.Connection) -> bool:
    row = conn.execute(
        "SELECT value FROM system_settings WHERE key = 'execution_enabled'"
    ).fetchone()
    return row is None or row["value"] == "true"


def _get_challenge_or_404(challenges: dict[str, ChallengePublic], cid: str) -> ChallengePublic:
    ch = challenges.get(cid)
    if ch is None:
        raise HTTPException(status_code=status.HTTP_404_NOT_FOUND, detail="Challenge not found.")
    return ch


def create_app(settings: Settings | None = None) -> FastAPI:
    cfg = settings or load_settings()
    init_db(cfg.db_path)
    challenges = load_public_challenges(cfg.challenges_dir, cfg.enabled_challenge_ids)
    worker = WorkerClient(cfg)
    templates = Jinja2Templates(directory=str(TEMPLATES_DIR))

    app = FastAPI(
        title="LabCheck Portal",
        docs_url=None,
        redoc_url=None,
        openapi_url=None,
    )
    app.mount("/static", StaticFiles(directory=str(STATIC_DIR)), name="static")

    @app.middleware("http")
    async def security_and_size_middleware(request: Request, call_next):
        cl = request.headers.get("content-length")
        if cl is not None:
            try:
                if int(cl) > cfg.max_body_bytes:
                    return JSONResponse(
                        status_code=status.HTTP_413_REQUEST_ENTITY_TOO_LARGE,
                        content={"detail": "Request body exceeds 256 KiB limit."},
                    )
            except ValueError:
                return JSONResponse(
                    status_code=status.HTTP_400_BAD_REQUEST,
                    content={"detail": "Invalid Content-Length header."},
                )
        response = await call_next(request)
        # Security headers (nosniff/DENY/Referrer/CSP/HSTS) are owned solely
        # by nginx — all ingress (funnel/cloudflare/SSH-tunnel) traverses it.
        # App-side duplicates removed in M15-B funnel phase so every
        # security header appears exactly once (Gemini checklist).
        return response

    def get_db() -> sqlite3.Connection:
        conn = connect_db(cfg.db_path)
        try:
            yield conn
        finally:
            conn.close()

    # ---------------- Health ----------------

    @app.get("/api/health")
    def api_health(conn: sqlite3.Connection = Depends(get_db)) -> dict[str, Any]:
        return {
            "status": "ok",
            "service": "LabCheck Portal",
            "stage": "option-b-slice1",
            "experiments": len({c.experiment for c in challenges.values()}),
            "challenges": len(challenges),
            "evaluation_cases": sum(c.test_count for c in challenges.values()),
            "exec_mode": cfg.exec_mode,
            "execution_enabled": _is_execution_enabled(conn),
        }

    # ---------------- HTML Pages ----------------

    @app.get("/", response_class=HTMLResponse)
    def page_root(request: Request, conn: sqlite3.Connection = Depends(get_db)):
        user = get_optional_user(conn, request)
        if user is not None:
            return RedirectResponse(url="/dashboard", status_code=status.HTTP_303_SEE_OTHER)
        return templates.TemplateResponse(
            request,
            "login.html",
            {"user": None, "challenges_count": len(challenges)},
        )

    @app.get("/login", response_class=HTMLResponse)
    def page_login(request: Request, conn: sqlite3.Connection = Depends(get_db)):
        user = get_optional_user(conn, request)
        if user is not None:
            return RedirectResponse(url="/dashboard", status_code=status.HTTP_303_SEE_OTHER)
        return templates.TemplateResponse(
            request,
            "login.html",
            {"user": None, "challenges_count": len(challenges)},
        )

    @app.get("/register", response_class=HTMLResponse)
    def page_register(request: Request, conn: sqlite3.Connection = Depends(get_db)):
        user = get_optional_user(conn, request)
        if user is not None:
            return RedirectResponse(url="/dashboard", status_code=status.HTTP_303_SEE_OTHER)
        return templates.TemplateResponse(request, "register.html", {"user": None})

    @app.get("/dashboard", response_class=HTMLResponse)
    def page_dashboard(request: Request, conn: sqlite3.Connection = Depends(get_db)):
        user = get_optional_user(conn, request)
        if user is None:
            return RedirectResponse(url="/login", status_code=status.HTTP_303_SEE_OTHER)
        return templates.TemplateResponse(request, "dashboard.html", {"user": user})

    @app.get("/challenges/{cid}", response_class=HTMLResponse)
    def page_workspace(cid: str, request: Request, conn: sqlite3.Connection = Depends(get_db)):
        user = get_optional_user(conn, request)
        if user is None:
            return RedirectResponse(url="/login", status_code=status.HTTP_303_SEE_OTHER)
        ch = _get_challenge_or_404(challenges, cid)
        return templates.TemplateResponse(
            request,
            "workspace.html",
            {"user": user, "challenge": ch, "exec_mode": cfg.exec_mode},
        )

    @app.get("/help", response_class=HTMLResponse)
    def page_help(request: Request, conn: sqlite3.Connection = Depends(get_db)):
        user = get_optional_user(conn, request)
        return templates.TemplateResponse(request, "help.html", {"user": user})

    @app.get("/admin", response_class=HTMLResponse)
    def page_admin(request: Request, conn: sqlite3.Connection = Depends(get_db)):
        user = get_optional_user(conn, request)
        if user is None:
            return RedirectResponse(url="/login", status_code=status.HTTP_303_SEE_OTHER)
        if user.role != "admin":
            raise HTTPException(status_code=status.HTTP_403_FORBIDDEN, detail="Admin access required.")
        return templates.TemplateResponse(request, "admin.html", {"user": user})

    # ---------------- Auth APIs ----------------

    @app.post("/api/auth/register")
    def api_register(
        body: RegisterRequest,
        request: Request,
        response: Response,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        ip = _client_ip(request)
        rate_limiter.check(f"register:{ip}", limit=10, window_sec=60)

        username = body.username.strip().lower()
        email = body.email.strip().lower() if body.email and body.email.strip() else None
        # Open registration (since 2026-12-30): no invite code required.
        # A code supplied by older clients is still validated/consumed
        # and assigns its cohort/role; absent/blank code -> plain student.
        raw_code = (body.invite_code or "").strip()
        now = utc_now_iso()
        cohort: str | None = None
        role = "student"
        inv = None

        with immediate_tx(conn):
            if raw_code:
                inv = conn.execute(
                    "SELECT * FROM invites WHERE code_hash = ?",
                    (hash_token(raw_code),),
                ).fetchone()
                if (
                    inv is None
                    or inv["revoked_at"] is not None
                    or inv["used_count"] >= inv["max_uses"]
                    or (inv["expires_at"] is not None and inv["expires_at"] <= now)
                ):
                    raise HTTPException(
                        status_code=status.HTTP_400_BAD_REQUEST,
                        detail="Invalid or expired invitation code.",
                    )
                cohort = inv["cohort"]
                role = inv["role"]

            existing = conn.execute(
                "SELECT 1 FROM users WHERE username = ? OR (? IS NOT NULL AND email = ?)",
                (username, email, email),
            ).fetchone()
            if existing is not None:
                raise HTTPException(
                    status_code=status.HTTP_409_CONFLICT,
                    detail="Username or email is already registered.",
                )

            cur = conn.execute(
                """
                INSERT INTO users(username, email, display_name, roll_no, cohort, role, password_hash, is_active, created_at)
                VALUES (?, ?, ?, ?, ?, ?, ?, 1, ?)
                """,
                (
                    username,
                    email,
                    body.display_name.strip(),
                    body.roll_no.strip() if body.roll_no else None,
                    cohort,
                    role,
                    hash_password(body.password),
                    now,
                ),
            )
            user_id = cur.lastrowid
            if inv is not None:
                conn.execute(
                    "UPDATE invites SET used_count = used_count + 1 WHERE id = ?",
                    (inv["id"],),
                )
            raw_token, csrf_token = create_session(
                conn,
                user_id,
                cfg.session_ttl_hours,
                request.headers.get("user-agent", ""),
            )
            log_audit(
                conn,
                user_id,
                "user_registered",
                "user",
                str(user_id),
                {
                    "invite_id": inv["id"] if inv is not None else None,
                    "cohort": cohort,
                    "open_registration": inv is None,
                },
            )

        set_session_cookie(response, raw_token, cfg)
        return {"ok": True, "username": username, "role": role, "csrf_token": csrf_token}

    @app.post("/api/auth/login")
    def api_login(
        body: LoginRequest,
        request: Request,
        response: Response,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        ip = _client_ip(request)
        ident = body.username.strip().lower()
        rate_limiter.check(f"login_ip:{ip}", limit=15, window_sec=60)
        rate_limiter.check(f"login_id:{ident}", limit=10, window_sec=60)

        row = conn.execute(
            "SELECT * FROM users WHERE username = ? OR email = ?",
            (ident, ident),
        ).fetchone()
        if row is None or not verify_password(row["password_hash"], body.password):
            with immediate_tx(conn):
                log_audit(conn, None, "login_failed", "username", ident)
            raise HTTPException(
                status_code=status.HTTP_401_UNAUTHORIZED,
                detail="Invalid credentials.",
            )
        if not bool(row["is_active"]):
            raise HTTPException(
                status_code=status.HTTP_403_FORBIDDEN,
                detail="Account is disabled. Contact your instructor.",
            )

        with immediate_tx(conn):
            raw_token, csrf_token = create_session(
                conn,
                row["id"],
                cfg.session_ttl_hours,
                request.headers.get("user-agent", ""),
            )
            conn.execute(
                "UPDATE users SET last_login_at = ? WHERE id = ?",
                (utc_now_iso(), row["id"]),
            )
            log_audit(conn, row["id"], "login_success", "user", str(row["id"]))

        set_session_cookie(response, raw_token, cfg)
        return {
            "ok": True,
            "username": row["username"],
            "display_name": row["display_name"],
            "role": row["role"],
            "csrf_token": csrf_token,
        }

    @app.post("/api/auth/logout")
    def api_logout(
        request: Request,
        response: Response,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        verify_csrf(user, request)
        with immediate_tx(conn):
            conn.execute(
                "UPDATE sessions SET revoked_at = ? WHERE id = ?",
                (utc_now_iso(), user.session_id),
            )
            log_audit(conn, user.id, "logout", "session", str(user.session_id))
        clear_session_cookie(response, cfg)
        return {"ok": True}

    @app.get("/api/auth/me")
    def api_me(
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        return {
            "id": user.id,
            "username": user.username,
            "display_name": user.display_name,
            "roll_no": user.roll_no,
            "cohort": user.cohort,
            "role": user.role,
            "csrf_token": user.csrf_token,
        }

    # ---------------- Challenge & Progress APIs ----------------

    @app.get("/api/challenges")
    def api_list_challenges(
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        draft_rows = conn.execute(
            "SELECT challenge_id, updated_at FROM drafts WHERE user_id = ?",
            (user.id,),
        ).fetchall()
        draft_map = {r["challenge_id"]: r["updated_at"] for r in draft_rows}

        attempt_rows = conn.execute(
            """
            SELECT challenge_id,
                   COUNT(*) AS attempt_count,
                   MAX(CASE WHEN status = 'ACCEPTED' THEN 1 ELSE 0 END) AS ever_accepted,
                   MAX(earned_marks) AS best_marks
            FROM attempts
            WHERE user_id = ?
            GROUP BY challenge_id
            """,
            (user.id,),
        ).fetchall()
        latest_rows = conn.execute(
            """
            SELECT a.challenge_id, a.status, a.earned_marks, a.passed_tests, a.total_tests, a.created_at
            FROM attempts a
            JOIN (
                SELECT challenge_id, MAX(attempt_no) AS max_no
                FROM attempts
                WHERE user_id = ?
                GROUP BY challenge_id
            ) m ON a.challenge_id = m.challenge_id AND a.attempt_no = m.max_no
            WHERE a.user_id = ?
            """,
            (user.id, user.id),
        ).fetchall()

        agg = {r["challenge_id"]: r for r in attempt_rows}
        latest = {r["challenge_id"]: r for r in latest_rows}

        result_items = []
        solved_count = 0
        total_best = 0.0
        total_max = 0

        for cid, ch in challenges.items():
            total_max += ch.marks
            a = agg.get(cid)
            l = latest.get(cid)
            ever_acc = bool(a["ever_accepted"]) if a else False
            best_m = float(a["best_marks"]) if a else 0.0
            if ever_acc:
                solved_count += 1
            total_best += best_m
            result_items.append(
                {
                    "id": ch.id,
                    "experiment": ch.experiment,
                    "question": ch.question,
                    "title": ch.title,
                    "marks": ch.marks,
                    "comparator": ch.comparator,
                    "output_mode": ch.output_mode,
                    "test_count": ch.test_count,
                    "attempt_count": int(a["attempt_count"]) if a else 0,
                    "ever_accepted": ever_acc,
                    "best_marks": best_m,
                    "latest_status": l["status"] if l else None,
                    "latest_at": l["created_at"] if l else None,
                    "has_draft": cid in draft_map,
                    "draft_updated_at": draft_map.get(cid),
                }
            )

        return {
            "challenges": result_items,
            "summary": {
                "solved": solved_count,
                "total_challenges": len(challenges),
                "total_best_marks": round(total_best, 2),
                "total_max_marks": total_max,
                "execution_enabled": _is_execution_enabled(conn),
                "exec_mode": cfg.exec_mode,
            },
        }

    @app.get("/api/challenges/{cid}")
    def api_get_challenge(
        cid: str,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        ch = _get_challenge_or_404(challenges, cid)

        draft = conn.execute(
            "SELECT source_code, version, updated_at FROM drafts WHERE user_id = ? AND challenge_id = ?",
            (user.id, cid),
        ).fetchone()

        return {
            "challenge": {
                "id": ch.id,
                "experiment": ch.experiment,
                "question": ch.question,
                "title": ch.title,
                "marks": ch.marks,
                "comparator": ch.comparator,
                "float_tolerance": ch.float_tolerance,
                "output_mode": ch.output_mode,
                "file_checks": list(ch.file_checks),
                "test_count": ch.test_count,
                "timeout_ms": ch.timeout_ms,
                "memory_limit_mb": ch.memory_limit_mb,
                "source_status": ch.source_status,
                "official_question": ch.official_question,
                "labcheck_task": ch.labcheck_task,
                "concepts": ch.concepts,
                "input_format": ch.input_format,
                "constraints": ch.constraints,
                "output_format": ch.output_format,
                "file_contract": ch.file_contract,
                "marks_note": ch.marks_note,
                "source_note": ch.source_note,
                "samples": [
                    {
                        "index": s.index,
                        "stdin_text": s.stdin_text,
                        "expected_stdout": s.expected_stdout,
                    }
                    for s in ch.samples
                ],
                "starter_code": ch.starter_code,
            },
            "draft": {
                "source_code": draft["source_code"] if draft else ch.starter_code,
                "version": int(draft["version"]) if draft else 0,
                "updated_at": draft["updated_at"] if draft else None,
                "is_persisted": draft is not None,
            },
            "execution_enabled": _is_execution_enabled(conn),
            "exec_mode": cfg.exec_mode,
        }

    # ---------------- Draft Autosave ----------------

    @app.put("/api/challenges/{cid}/draft")
    def api_save_draft(
        cid: str,
        body: DraftSaveRequest,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        verify_csrf(user, request)
        _get_challenge_or_404(challenges, cid)
        if len(body.source_code.encode("utf-8")) > cfg.max_source_bytes:
            raise HTTPException(status_code=status.HTTP_400_BAD_REQUEST, detail="Source exceeds 64 KiB.")

        now = utc_now_iso()
        with immediate_tx(conn):
            row = conn.execute(
                "SELECT version FROM drafts WHERE user_id = ? AND challenge_id = ?",
                (user.id, cid),
            ).fetchone()
            current_ver = int(row["version"]) if row else 0
            if body.expected_version is not None and body.expected_version != current_ver:
                raise HTTPException(
                    status_code=status.HTTP_409_CONFLICT,
                    detail="Draft was updated in another tab or session.",
                )
            new_ver = current_ver + 1
            if row is None:
                conn.execute(
                    "INSERT INTO drafts(user_id, challenge_id, source_code, version, updated_at) VALUES (?, ?, ?, ?, ?)",
                    (user.id, cid, body.source_code, new_ver, now),
                )
            else:
                conn.execute(
                    "UPDATE drafts SET source_code = ?, version = ?, updated_at = ? WHERE user_id = ? AND challenge_id = ?",
                    (body.source_code, new_ver, now, user.id, cid),
                )
        return {"ok": True, "version": new_ver, "updated_at": now}

    # ---------------- Run & Submit ----------------

    @app.post("/api/challenges/{cid}/run")
    async def api_run_challenge(
        cid: str,
        body: RunRequest,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        verify_csrf(user, request)
        ch = _get_challenge_or_404(challenges, cid)
        rate_limiter.check(f"exec:{user.id}", limit=12, window_sec=60)

        if not _is_execution_enabled(conn):
            raise HTTPException(
                status_code=status.HTTP_503_SERVICE_UNAVAILABLE,
                detail="Code execution is currently paused by an administrator.",
            )
        if not body.source_code.strip():
            raise HTTPException(status_code=status.HTTP_400_BAD_REQUEST, detail="Source code is empty.")

        try:
            out = await worker.run_custom(user.id, ch, body.source_code, body.stdin_text)
        except ExecutionUnavailableError as exc:
            raise HTTPException(status_code=exc.http_status, detail=exc.message)

        return {
            "compiled_ok": out.compiled_ok,
            "compile_timed_out": out.compile_timed_out,
            "compile_diagnostics": out.compile_diagnostics,
            "hints": extract_beginner_hints(out.compile_diagnostics),
            "infra_error": out.infra_error,
            "timed_out": out.timed_out,
            "output_limit_exceeded": out.output_limit_exceeded,
            "exited_normally": out.exited_normally,
            "exit_code": out.exit_code,
            "term_signal": out.term_signal,
            "elapsed_ms": out.elapsed_ms,
            "stdout": out.stdout_text,
            "stdout_truncated": out.stdout_truncated,
            "stderr": out.stderr_text,
            "stderr_truncated": out.stderr_truncated,
            "artifact_name": out.artifact_name,
            "artifact_preview": out.artifact_preview,
            "artifact_status": out.artifact_status,
        }

    @app.post("/api/challenges/{cid}/submit")
    async def api_submit_challenge(
        cid: str,
        body: SubmitRequest,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        verify_csrf(user, request)
        ch = _get_challenge_or_404(challenges, cid)
        rate_limiter.check(f"exec:{user.id}", limit=12, window_sec=60)

        if not _is_execution_enabled(conn):
            raise HTTPException(
                status_code=status.HTTP_503_SERVICE_UNAVAILABLE,
                detail="Submission grading is currently paused by an administrator.",
            )
        if not body.source_code.strip():
            raise HTTPException(status_code=status.HTTP_400_BAD_REQUEST, detail="Source code is empty.")

        try:
            grade = await worker.evaluate_submission(user.id, ch, body.source_code)
        except ExecutionUnavailableError as exc:
            raise HTTPException(status_code=exc.http_status, detail=exc.message)

        now = utc_now_iso()
        with immediate_tx(conn):
            row = conn.execute(
                "SELECT COALESCE(MAX(attempt_no), 0) AS max_no FROM attempts WHERE user_id = ? AND challenge_id = ?",
                (user.id, cid),
            ).fetchone()
            attempt_no = int(row["max_no"]) + 1
            cur = conn.execute(
                """
                INSERT INTO attempts(
                    user_id, challenge_id, attempt_no, source_code, status,
                    passed_tests, total_tests, earned_marks, max_marks,
                    compile_diagnostics, summary, created_at
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    user.id,
                    cid,
                    attempt_no,
                    body.source_code,
                    grade.status,
                    grade.passed_tests,
                    grade.total_tests,
                    grade.earned_marks,
                    grade.max_marks,
                    grade.compile_diagnostics,
                    grade.summary,
                    now,
                ),
            )
            attempt_id = cur.lastrowid
            for t in grade.tests:
                conn.execute(
                    """
                    INSERT INTO attempt_test_results(
                        attempt_id, test_index, status, elapsed_ms, exit_code, term_signal, safe_detail
                    ) VALUES (?, ?, ?, ?, ?, ?, ?)
                    """,
                    (
                        attempt_id,
                        t.test_index,
                        t.status,
                        t.elapsed_ms,
                        t.exit_code,
                        t.term_signal,
                        t.safe_detail,
                    ),
                )

        return {
            "attempt_id": attempt_id,
            "attempt_no": attempt_no,
            "challenge_id": grade.challenge_id,
            "status": grade.status,
            "passed_tests": grade.passed_tests,
            "total_tests": grade.total_tests,
            "earned_marks": grade.earned_marks,
            "max_marks": grade.max_marks,
            "has_warnings": grade.has_warnings,
            "compile_diagnostics": grade.compile_diagnostics,
            "hints": extract_beginner_hints(grade.compile_diagnostics),
            "summary": grade.summary,
            "created_at": now,
            "tests": [
                {
                    "test_index": t.test_index,
                    "status": t.status,
                    "elapsed_ms": t.elapsed_ms,
                    "exit_code": t.exit_code,
                    "term_signal": t.term_signal,
                    "safe_detail": t.safe_detail,
                }
                for t in grade.tests
            ],
        }

    @app.get("/api/challenges/{cid}/attempts")
    def api_list_attempts(
        cid: str,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        _get_challenge_or_404(challenges, cid)
        rows = conn.execute(
            """
            SELECT id, attempt_no, status, passed_tests, total_tests, earned_marks, max_marks, summary, created_at
            FROM attempts
            WHERE user_id = ? AND challenge_id = ?
            ORDER BY attempt_no DESC
            LIMIT 50
            """,
            (user.id, cid),
        ).fetchall()
        return {"attempts": [dict(r) for r in rows]}

    @app.get("/api/attempts/{attempt_id}")
    def api_get_attempt(
        attempt_id: int,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        user = require_user(conn, request)
        row = conn.execute("SELECT * FROM attempts WHERE id = ?", (attempt_id,)).fetchone()
        if row is None:
            raise HTTPException(status_code=status.HTTP_404_NOT_FOUND, detail="Attempt not found.")
        if row["user_id"] != user.id and user.role != "admin":
            raise HTTPException(status_code=status.HTTP_403_FORBIDDEN, detail="Access denied.")
        tests = conn.execute(
            "SELECT test_index, status, elapsed_ms, exit_code, term_signal, safe_detail FROM attempt_test_results WHERE attempt_id = ? ORDER BY test_index ASC",
            (attempt_id,),
        ).fetchall()
        return {
            "attempt": dict(row),
            "hints": extract_beginner_hints(row["compile_diagnostics"]),
            "tests": [dict(t) for t in tests],
        }

    # ---------------- Admin APIs ----------------

    @app.get("/api/admin/overview")
    def api_admin_overview(
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        require_admin(conn, request)
        users = conn.execute(
            "SELECT id, username, email, display_name, roll_no, cohort, role, is_active, created_at, last_login_at FROM users ORDER BY id DESC"
        ).fetchall()
        invites = conn.execute(
            "SELECT id, role, cohort, max_uses, used_count, expires_at, revoked_at, note, created_at FROM invites ORDER BY id DESC LIMIT 50"
        ).fetchall()
        audits = conn.execute(
            "SELECT id, actor_user_id, action, target_type, target_id, metadata_json, created_at FROM audit_logs ORDER BY id DESC LIMIT 50"
        ).fetchall()
        return {
            "execution_enabled": _is_execution_enabled(conn),
            "exec_mode": cfg.exec_mode,
            "users": [dict(u) for u in users],
            "invites": [dict(i) for i in invites],
            "audit_logs": [dict(a) for a in audits],
        }

    @app.post("/api/admin/invites")
    def api_admin_create_invite(
        body: InviteCreateRequest,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        admin = require_admin(conn, request)
        verify_csrf(admin, request)
        code = secrets.token_urlsafe(12)
        now = utc_now_iso()
        expires_at = None
        if body.expires_hours is not None:
            from datetime import datetime, timedelta, timezone

            expires_at = (
                datetime.now(timezone.utc) + timedelta(hours=body.expires_hours)
            ).strftime("%Y-%m-%dT%H:%M:%SZ")

        with immediate_tx(conn):
            cur = conn.execute(
                """
                INSERT INTO invites(code_hash, role, cohort, max_uses, used_count, expires_at, created_by, note, created_at)
                VALUES (?, ?, ?, ?, 0, ?, ?, ?, ?)
                """,
                (
                    hash_token(code),
                    body.role,
                    body.cohort.strip() if body.cohort else None,
                    body.max_uses,
                    expires_at,
                    admin.id,
                    body.note.strip(),
                    now,
                ),
            )
            log_audit(conn, admin.id, "invite_created", "invite", str(cur.lastrowid))
        return {"ok": True, "invite_id": cur.lastrowid, "invite_code": code, "expires_at": expires_at}

    @app.post("/api/admin/users/{target_user_id}/toggle-active")
    def api_admin_toggle_user(
        target_user_id: int,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        admin = require_admin(conn, request)
        verify_csrf(admin, request)
        if target_user_id == admin.id:
            raise HTTPException(status_code=status.HTTP_400_BAD_REQUEST, detail="Cannot disable yourself.")
        with immediate_tx(conn):
            row = conn.execute("SELECT is_active FROM users WHERE id = ?", (target_user_id,)).fetchone()
            if row is None:
                raise HTTPException(status_code=status.HTTP_404_NOT_FOUND, detail="User not found.")
            new_state = 0 if bool(row["is_active"]) else 1
            conn.execute("UPDATE users SET is_active = ? WHERE id = ?", (new_state, target_user_id))
            if new_state == 0:
                conn.execute(
                    "UPDATE sessions SET revoked_at = ? WHERE user_id = ? AND revoked_at IS NULL",
                    (utc_now_iso(), target_user_id),
                )
            log_audit(
                conn,
                admin.id,
                "user_toggle_active",
                "user",
                str(target_user_id),
                {"is_active": bool(new_state)},
            )
        return {"ok": True, "is_active": bool(new_state)}

    @app.post("/api/admin/execution/toggle")
    def api_admin_toggle_execution(
        body: ExecutionToggleRequest,
        request: Request,
        conn: sqlite3.Connection = Depends(get_db),
    ) -> dict[str, Any]:
        admin = require_admin(conn, request)
        verify_csrf(admin, request)
        val = "true" if body.enabled else "false"
        now = utc_now_iso()
        with immediate_tx(conn):
            conn.execute(
                "INSERT INTO system_settings(key, value, updated_at) VALUES ('execution_enabled', ?, ?) "
                "ON CONFLICT(key) DO UPDATE SET value = excluded.value, updated_at = excluded.updated_at",
                (val, now),
            )
            log_audit(conn, admin.id, "execution_toggled", "setting", "execution_enabled", {"enabled": body.enabled})
        return {"ok": True, "execution_enabled": body.enabled}

    return app


app = create_app()
