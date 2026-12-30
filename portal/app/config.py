from __future__ import annotations

import os
from dataclasses import dataclass
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[2]
PORTAL_ROOT = Path(__file__).resolve().parents[1]


@dataclass(frozen=True)
class Settings:
    repo_root: Path
    challenges_dir: Path
    worker_bin: Path
    db_path: Path
    cookie_secure: bool
    session_ttl_hours: int
    exec_mode: str  # "disabled" | "mock" | "local_dev" | "execd"
    max_concurrent_exec: int
    max_source_bytes: int
    max_stdin_bytes: int
    max_body_bytes: int
    enabled_challenge_ids: frozenset[str] | None
    # Unix socket of labcheck-execd (M13); used only in "execd" mode.
    # Default keeps existing Settings(...) constructions (tests) working.
    execd_sock: Path = Path("/run/labcheck-execd/execd.sock")


def load_settings() -> Settings:
    raw_enabled = os.getenv("LABCHECK_ENABLED_CHALLENGES", "").strip()
    enabled_ids: frozenset[str] | None = None
    if raw_enabled:
        enabled_ids = frozenset(x.strip() for x in raw_enabled.split(",") if x.strip())

    exec_mode = os.getenv("LABCHECK_EXEC_MODE", "disabled").strip().lower()
    if exec_mode not in {"disabled", "mock", "local_dev", "execd"}:
        exec_mode = "disabled"

    return Settings(
        repo_root=Path(os.getenv("LABCHECK_REPO_ROOT", str(REPO_ROOT))),
        challenges_dir=Path(
            os.getenv("LABCHECK_CHALLENGES_DIR", str(REPO_ROOT / "data" / "challenges"))
        ),
        worker_bin=Path(
            os.getenv("LABCHECK_WORKER_BIN", str(REPO_ROOT / "build" / "labcheck_eval_worker"))
        ),
        db_path=Path(os.getenv("LABCHECK_DB_PATH", str(PORTAL_ROOT / "data" / "labcheck.db"))),
        cookie_secure=os.getenv("LABCHECK_COOKIE_SECURE", "false").strip().lower() == "true",
        session_ttl_hours=int(os.getenv("LABCHECK_SESSION_TTL_HOURS", "24")),
        exec_mode=exec_mode,
        max_concurrent_exec=max(1, min(4, int(os.getenv("LABCHECK_MAX_CONCURRENT_EXEC", "3")))),
        max_source_bytes=65536,
        max_stdin_bytes=65536,
        max_body_bytes=262144,
        enabled_challenge_ids=enabled_ids,
        execd_sock=Path(os.getenv("LABCHECK_EXECD_SOCK", "/run/labcheck-execd/execd.sock")),
    )
