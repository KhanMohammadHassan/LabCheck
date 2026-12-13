from __future__ import annotations

import asyncio
import base64
import glob
import json
import socket
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path

from .challenges import ChallengePublic
from .config import Settings


@dataclass(frozen=True)
class ExecutionUnavailableError(Exception):
    message: str
    # HTTP mapping: 503 = service unavailable (disabled/execd down);
    # 409 = per-user busy (same-user concurrent job) — remapped in
    # Gate M15-B so user double-clicks are not conflated with outages.
    http_status: int = 503


@dataclass(frozen=True)
class RunOutcome:
    compiled_ok: bool
    compile_timed_out: bool
    compile_diagnostics: str
    infra_error: bool
    timed_out: bool
    output_limit_exceeded: bool
    exited_normally: bool
    exit_code: int
    term_signal: int
    elapsed_ms: int
    stdout_text: str
    stdout_truncated: bool
    stderr_text: str
    stderr_truncated: bool
    artifact_name: str | None
    artifact_preview: str | None
    artifact_status: str | None


@dataclass(frozen=True)
class TestCaseOutcome:
    test_index: int
    status: str
    exit_code: int
    term_signal: int
    elapsed_ms: int
    safe_detail: str


@dataclass(frozen=True)
class GradeOutcome:
    challenge_id: str
    status: str
    passed_tests: int
    total_tests: int
    earned_marks: float
    max_marks: int
    has_warnings: bool
    compile_diagnostics: str
    summary: str
    tests: tuple[TestCaseOutcome, ...]


def _b64_to_display_text(b64_str: str) -> str:
    if not b64_str:
        return ""
    raw = base64.b64decode(b64_str.encode("ascii"), validate=False)
    return raw.decode("utf-8", errors="replace")


class WorkerClient:
    """Two-stage execution client with global concurrency semaphore and per-user lock."""

    def __init__(self, settings: Settings) -> None:
        self._settings = settings
        self._sem = asyncio.Semaphore(settings.max_concurrent_exec)
        self._active_users: set[int] = set()

    def is_user_busy(self, user_id: int) -> bool:
        return user_id in self._active_users

    async def run_custom(
        self,
        user_id: int,
        challenge: ChallengePublic,
        source_code: str,
        stdin_text: str,
    ) -> RunOutcome:
        if self._settings.exec_mode == "disabled":
            raise ExecutionUnavailableError(
                "Code execution is temporarily disabled until sandbox verification completes."
            )
        if user_id in self._active_users:
            raise ExecutionUnavailableError("You already have an active execution in progress.", http_status=409)

        self._active_users.add(user_id)
        try:
            async with self._sem:
                if self._settings.exec_mode == "mock":
                    return self._mock_run(challenge, source_code, stdin_text)
                if self._settings.exec_mode == "execd":
                    return await asyncio.to_thread(
                        self._execd_run_sync, challenge, source_code, stdin_text
                    )
                return await asyncio.to_thread(
                    self._local_run_sync, challenge, source_code, stdin_text
                )
        finally:
            self._active_users.discard(user_id)

    async def evaluate_submission(
        self,
        user_id: int,
        challenge: ChallengePublic,
        source_code: str,
    ) -> GradeOutcome:
        if self._settings.exec_mode == "disabled":
            raise ExecutionUnavailableError(
                "Code submission grading is temporarily disabled until sandbox verification completes."
            )
        if user_id in self._active_users:
            raise ExecutionUnavailableError("You already have an active submission in progress.", http_status=409)

        self._active_users.add(user_id)
        try:
            async with self._sem:
                if self._settings.exec_mode == "mock":
                    return self._mock_grade(challenge, source_code)
                if self._settings.exec_mode == "execd":
                    return await asyncio.to_thread(
                        self._execd_grade_sync, challenge, source_code
                    )
                return await asyncio.to_thread(self._local_grade_sync, challenge, source_code)
        finally:
            self._active_users.discard(user_id)

    def _mock_run(self, challenge: ChallengePublic, source_code: str, stdin_text: str) -> RunOutcome:
        if "syntax_error" in source_code:
            return RunOutcome(
                compiled_ok=False,
                compile_timed_out=False,
                compile_diagnostics="solution.c:1:1: error: expected ';' before '}' token",
                infra_error=False,
                timed_out=False,
                output_limit_exceeded=False,
                exited_normally=False,
                exit_code=-1,
                term_signal=0,
                elapsed_ms=12,
                stdout_text="",
                stdout_truncated=False,
                stderr_text="",
                stderr_truncated=False,
                artifact_name=None,
                artifact_preview=None,
                artifact_status=None,
            )
        sample_out = challenge.samples[0].expected_stdout if challenge.samples else "Mock output\n"
        return RunOutcome(
            compiled_ok=True,
            compile_timed_out=False,
            compile_diagnostics="",
            infra_error=False,
            timed_out=False,
            output_limit_exceeded=False,
            exited_normally=True,
            exit_code=0,
            term_signal=0,
            elapsed_ms=4,
            stdout_text=sample_out if not stdin_text else sample_out,
            stdout_truncated=False,
            stderr_text="",
            stderr_truncated=False,
            artifact_name=challenge.file_checks[0] if challenge.file_checks else None,
            artifact_preview="MockArtifact" if challenge.file_checks else None,
            artifact_status="regular" if challenge.file_checks else None,
        )

    def _mock_grade(self, challenge: ChallengePublic, source_code: str) -> GradeOutcome:
        if "syntax_error" in source_code:
            return GradeOutcome(
                challenge_id=challenge.id,
                status="COMPILE_ERROR",
                passed_tests=0,
                total_tests=challenge.test_count,
                earned_marks=0.0,
                max_marks=challenge.marks,
                has_warnings=False,
                compile_diagnostics="solution.c:1:1: error: mock syntax error",
                summary=f"Compilation failed (0/{challenge.test_count} tests run)",
                tests=(),
            )
        accepted = "int main" in source_code and "WRONG" not in source_code
        passed = challenge.test_count if accepted else 0
        status_str = "ACCEPTED" if accepted else "FAILED"
        earned = float(challenge.marks) if accepted else 0.0
        tests = tuple(
            TestCaseOutcome(
                test_index=i,
                status="PASS" if accepted else "WRONG_ANSWER",
                exit_code=0,
                term_signal=0,
                elapsed_ms=3,
                safe_detail="Passed (3 ms)" if accepted else "Line 1 output mismatch",
            )
            for i in range(1, challenge.test_count + 1)
        )
        return GradeOutcome(
            challenge_id=challenge.id,
            status=status_str,
            passed_tests=passed,
            total_tests=challenge.test_count,
            earned_marks=earned,
            max_marks=challenge.marks,
            has_warnings=False,
            compile_diagnostics="",
            summary=f"{status_str} ({passed}/{challenge.test_count} tests passed, {earned:.2f}/{challenge.marks} marks)",
            tests=tests,
        )

    # -- labcheck-execd transport (M13) -----------------------------------
    # The portal never talks to Docker directly. It sends one strict JSON
    # request per connection to the root-owned broker and receives either
    # a sandbox-run result ("run") or Stage-1 JSON ("stage1") for trusted
    # grade-batch comparison on this side of the trust boundary.

    _EXECD_MAX_RESPONSE_BYTES = 16 * 1024 * 1024

    def _execd_request(self, payload: dict) -> dict:
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
                sock.settimeout(120)
                sock.connect(str(self._settings.execd_sock))
                sock.sendall((json.dumps(payload) + "\n").encode("utf-8"))
                sock.shutdown(socket.SHUT_WR)
                chunks: list[bytes] = []
                total = 0
                while True:
                    chunk = sock.recv(65536)
                    if not chunk:
                        break
                    total += len(chunk)
                    if total > self._EXECD_MAX_RESPONSE_BYTES:
                        raise ExecutionUnavailableError("Execution service response too large.")
                    chunks.append(chunk)
        except ExecutionUnavailableError:
            raise
        except OSError as exc:
            raise ExecutionUnavailableError("Execution service unavailable.") from exc
        try:
            resp = json.loads(b"".join(chunks).decode("utf-8"))
        except (ValueError, UnicodeDecodeError) as exc:
            raise ExecutionUnavailableError("Execution service unavailable.") from exc
        if not isinstance(resp, dict) or not resp.get("ok"):
            message = resp.get("error") if isinstance(resp, dict) else None
            raise ExecutionUnavailableError(
                message if isinstance(message, str) and message else "Execution service unavailable."
            )
        return resp

    def _execd_payload(self, challenge: ChallengePublic, source_code: str, mode: str) -> dict:
        return {
            "mode": mode,
            "challenge_id": challenge.id,
            "source_code": source_code,
            "timeout_ms": challenge.timeout_ms,
            "memory_mb": challenge.memory_limit_mb,
            "output_limit_bytes": challenge.output_limit_bytes,
            "max_open_fds": challenge.max_open_fds,
            "artifacts": list(challenge.file_checks),
        }

    def _execd_run_sync(
        self, challenge: ChallengePublic, source_code: str, stdin_text: str
    ) -> RunOutcome:
        payload = self._execd_payload(challenge, source_code, "run")
        payload["stdin_text"] = stdin_text
        resp = self._execd_request(payload)
        return self._parse_run_outcome(resp["run"])

    def _execd_grade_sync(
        self, challenge: ChallengePublic, source_code: str
    ) -> GradeOutcome:
        payload = self._execd_payload(challenge, source_code, "evaluate")
        resp = self._execd_request(payload)
        return self._grade_from_stage1(challenge, json.dumps(resp["stage1"]))

    @staticmethod
    def _parse_run_outcome(data: dict) -> RunOutcome:
        comp = data["compile"]
        run = data["run"]
        diag = _b64_to_display_text(comp.get("diagnostics_b64", ""))
        if not comp["compiled_ok"] or run is None:
            return RunOutcome(
                compiled_ok=False,
                compile_timed_out=bool(comp["timed_out"]),
                compile_diagnostics=diag,
                infra_error=bool(comp["infra_error"]),
                timed_out=False,
                output_limit_exceeded=False,
                exited_normally=False,
                exit_code=-1,
                term_signal=0,
                elapsed_ms=int(comp["elapsed_ms"]),
                stdout_text="",
                stdout_truncated=False,
                stderr_text="",
                stderr_truncated=False,
                artifact_name=None,
                artifact_preview=None,
                artifact_status=None,
            )

        art_name = None
        art_preview = None
        art_status = None
        if run.get("artifacts"):
            a0 = run["artifacts"][0]
            art_name = a0["rel_path"]
            if not a0["exists"]:
                art_status = "missing"
            elif not a0["is_regular_file"]:
                art_status = "not_regular_file"
            elif a0["size_exceeded"]:
                art_status = "size_exceeded"
            else:
                art_status = "regular"
                art_preview = _b64_to_display_text(a0.get("data_b64", ""))

        return RunOutcome(
            compiled_ok=True,
            compile_timed_out=False,
            compile_diagnostics=diag,
            infra_error=bool(run["infra_error"]),
            timed_out=bool(run["timed_out"]),
            output_limit_exceeded=bool(run["output_limit_exceeded"]),
            exited_normally=bool(run["exited_normally"]),
            exit_code=int(run["exit_code"]),
            term_signal=int(run["term_signal"]),
            elapsed_ms=int(run["elapsed_ms"]),
            stdout_text=_b64_to_display_text(run.get("stdout_b64", "")),
            stdout_truncated=bool(run["stdout_truncated"]),
            stderr_text=_b64_to_display_text(run.get("stderr_b64", "")),
            stderr_truncated=bool(run["stderr_truncated"]),
            artifact_name=art_name,
            artifact_preview=art_preview,
            artifact_status=art_status,
        )

    def _grade_from_stage1(self, challenge: ChallengePublic, stage1_json: str) -> GradeOutcome:
        """Trusted Stage 2: grade-batch compares captured bytes to hidden data."""
        worker = str(self._settings.worker_bin)
        with tempfile.TemporaryDirectory(prefix="lc_grade2_") as tmp:
            s1_json_file = Path(tmp) / "stage1.json"
            s1_json_file.write_text(stage1_json, encoding="utf-8")
            p2 = subprocess.run(
                [
                    worker,
                    "--mode",
                    "grade-batch",
                    "--challenges-root",
                    str(self._settings.challenges_dir),
                    "--challenge-id",
                    challenge.id,
                    "--stage1-json",
                    str(s1_json_file),
                ],
                capture_output=True,
                text=True,
                timeout=15,
            )
            if p2.returncode != 0:
                raise ExecutionUnavailableError("Stage 2 grading worker failed.")
            res = json.loads(p2.stdout)
            if res["status"] == "INFRA_ERROR":
                raise ExecutionUnavailableError("Infrastructure error during evaluation.")

            tests = tuple(
                TestCaseOutcome(
                    test_index=int(t["test_index"]),
                    status=t["status"],
                    exit_code=int(t["exit_code"]),
                    term_signal=int(t["term_signal"]),
                    elapsed_ms=int(t["elapsed_ms"]),
                    safe_detail=t["detail"],
                )
                for t in res.get("tests", [])
            )
            return GradeOutcome(
                challenge_id=res["challenge_id"],
                status=res["status"],
                passed_tests=int(res["passed_tests"]),
                total_tests=int(res["total_tests"]),
                earned_marks=float(res["earned_marks"]),
                max_marks=int(res["max_marks"]),
                has_warnings=bool(res["has_warnings"]),
                compile_diagnostics=_b64_to_display_text(res.get("compile_diagnostics_b64", "")),
                summary=res["summary"],
                tests=tests,
            )

    def _local_run_sync(
        self,
        challenge: ChallengePublic,
        source_code: str,
        stdin_text: str,
    ) -> RunOutcome:
        worker = str(self._settings.worker_bin)
        with tempfile.TemporaryDirectory(prefix="lc_run_") as tmp:
            tmp_path = Path(tmp)
            src_file = tmp_path / "solution.c"
            bin_file = tmp_path / "solution.bin"
            in_file = tmp_path / "stdin.txt"
            src_file.write_text(source_code, encoding="utf-8")
            in_file.write_text(stdin_text, encoding="utf-8")

            cmd = [
                worker,
                "--mode",
                "sandbox-run",
                "--source",
                str(src_file),
                "--binary",
                str(bin_file),
                "--work-root",
                str(tmp_path),
                "--stdin",
                str(in_file),
                "--timeout-ms",
                str(challenge.timeout_ms),
                "--mem-mb",
                str(challenge.memory_limit_mb),
                "--output-limit",
                str(challenge.output_limit_bytes),
                "--max-fds",
                str(challenge.max_open_fds),
            ]
            for fc in challenge.file_checks:
                cmd.extend(["--artifact", fc])

            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
            if proc.returncode != 0:
                raise ExecutionUnavailableError("Execution worker failed.")
            data = json.loads(proc.stdout)
            return self._parse_run_outcome(data)

    def _local_grade_sync(
        self,
        challenge: ChallengePublic,
        source_code: str,
    ) -> GradeOutcome:
        worker = str(self._settings.worker_bin)
        bundle_dir = (
            self._settings.challenges_dir
            / f"experiment_{challenge.experiment:02d}"
            / f"Q{challenge.id.split('-Q')[1]}"
        )
        in_files = sorted(glob.glob(str(bundle_dir / "tests" / "*.in")))
        if not in_files:
            raise ExecutionUnavailableError("Challenge test inputs unavailable.")

        with tempfile.TemporaryDirectory(prefix="lc_grade_") as tmp:
            tmp_path = Path(tmp)
            src_file = tmp_path / "solution.c"
            bin_file = tmp_path / "solution.bin"
            manifest_file = tmp_path / "manifest.txt"
            s1_json_file = tmp_path / "stage1.json"

            src_file.write_text(source_code, encoding="utf-8")
            lines = [
                f"{challenge.timeout_ms} {challenge.memory_limit_mb} "
                f"{challenge.output_limit_bytes} {challenge.max_open_fds} {len(challenge.file_checks)}"
            ]
            lines.extend(challenge.file_checks)
            lines.extend(in_files)
            manifest_file.write_text("\n".join(lines) + "\n", encoding="utf-8")

            p1 = subprocess.run(
                [
                    worker,
                    "--mode",
                    "sandbox-batch",
                    "--source",
                    str(src_file),
                    "--binary",
                    str(bin_file),
                    "--work-root",
                    str(tmp_path),
                    "--manifest",
                    str(manifest_file),
                ],
                capture_output=True,
                text=True,
                timeout=30,
            )
            if p1.returncode != 0:
                raise ExecutionUnavailableError("Stage 1 execution worker failed.")
            s1_json_file.write_text(p1.stdout, encoding="utf-8")

            return self._grade_from_stage1(challenge, p1.stdout)
