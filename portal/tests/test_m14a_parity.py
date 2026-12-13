"""M14-A (ChatGPT F5): all-21 web generalization + differential parity.

1) Every challenge's reference solution is ACCEPTED through the real
   portal API (GET challenge leak checks + POST submit), 112/112 cases.
2) Differential fixtures: for each negative/edge case, the ORIGINAL C
   evaluator (evaluator_evaluate_submission via a small harness linking
   CORE_OBJS) and the web pipeline (portal API -> worker two-stage)
   must agree exactly on status / passed / total / earned marks and
   per-test statuses. A machine-readable report is written to
   tmp_path/differential_report.json.

Fixtures are distributed round-robin over 3 seeded students to stay
under the per-user execution rate limit (12/min).
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

from fastapi.testclient import TestClient

PORTAL_DIR = Path(__file__).resolve().parents[1]
REPO_ROOT = PORTAL_DIR.parent
sys.path.insert(0, str(PORTAL_DIR))

import pytest  # noqa: E402

from app import auth as _auth  # noqa: E402
from app.auth import hash_token  # noqa: E402
from app.config import Settings  # noqa: E402


@pytest.fixture(autouse=True)
def _reset_rate_limiter():
    # The limiter is a process-global singleton keyed by user id/IP;
    # each test here uses a fresh DB (ids restart at 1), so clear the
    # sliding windows between tests to simulate window expiry.
    _auth.rate_limiter._hits.clear()
    yield
    _auth.rate_limiter._hits.clear()
from app.db import connect_db, immediate_tx, init_db, utc_now_iso  # noqa: E402
from app.main import create_app  # noqa: E402

WORKER = REPO_ROOT / "build" / "labcheck_eval_worker"
CHALLENGES_DIR = REPO_ROOT / "data" / "challenges"
HARNESS_SRC = PORTAL_DIR / "tests" / "differential_main.c"

PRIME_C = (
    "#include <stdio.h>\n"
    "int main(void){\n"
    "  int n; if(scanf(\"%d\", &n)!=1) return 0;\n"
    "  if(n<=1){ printf(\"%d is not a prime number.\\n\", n); return 0; }\n"
    "  for(int i=2; i*i<=n; i++){\n"
    "    if(n%i==0){ printf(\"%d is not a prime number.\\n\", n); return 0; }\n"
    "  }\n"
    "  printf(\"%d is a prime number.\\n\", n);\n"
    "  return 0;\n"
    "}\n"
)


def _make_settings(tmp_path: Path, enabled=None) -> Settings:
    return Settings(
        repo_root=REPO_ROOT,
        challenges_dir=CHALLENGES_DIR,
        worker_bin=WORKER,
        db_path=tmp_path / "m14a.db",
        cookie_secure=False,
        session_ttl_hours=24,
        exec_mode="local_dev",
        max_concurrent_exec=3,
        max_source_bytes=65536,
        max_stdin_bytes=65536,
        max_body_bytes=262144,
        enabled_challenge_ids=enabled,
    )


def _seed_students(db_path: Path, count: int) -> list[str]:
    init_db(db_path)
    conn = connect_db(db_path)
    with immediate_tx(conn):
        conn.execute(
            """
            INSERT INTO users(username, email, display_name, role, password_hash, is_active, created_at)
            VALUES ('instructor', 'inst@example.com', 'Instructor', 'admin', ?, 1, ?)
            """,
            (__import__("app.auth", fromlist=["hash_password"]).hash_password("AdminPass12345"), utc_now_iso()),
        )
        for i in range(count):
            conn.execute(
                """
                INSERT INTO invites(code_hash, role, cohort, max_uses, used_count, created_at)
                VALUES (?, 'student', 'FE-E-2026', 1, 0, ?)
                """,
                (hash_token(f"INVITE-M14A-{i}"), utc_now_iso()),
            )
    conn.close()
    return [f"m14a_user{i}" for i in range(count)]


def _register_students(app, usernames: list[str]) -> list[tuple[TestClient, str]]:
    out = []
    for i, username in enumerate(usernames):
        client = TestClient(app)
        r = client.post(
            "/api/auth/register",
            json={
                "invite_code": f"INVITE-M14A-{i}",
                "username": username,
                "display_name": username.title(),
                "password": "Password1234",
            },
        )
        assert r.status_code == 200, r.text
        out.append((client, r.json()["csrf_token"]))
    return out


def _build_harness(tmp_path: Path) -> Path:
    dst = tmp_path / "differential_harness"
    cmd = [
        "gcc", "-std=c11", "-Wall", "-Wextra", "-pedantic", "-O2",
        "-D_POSIX_C_SOURCE=200809L", f"-I{REPO_ROOT / 'include'}",
        str(REPO_ROOT / "src" / "challenge.c"),
        str(REPO_ROOT / "src" / "compiler.c"),
        str(REPO_ROOT / "src" / "process_runner.c"),
        str(REPO_ROOT / "src" / "evaluator.c"),
        str(HARNESS_SRC),
        "-lm", "-o", str(dst),
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
    assert proc.returncode == 0, proc.stderr[-2000:]
    return dst


def _baseline(harness: Path, tmp_path: Path, tag: str, cid: str, source: str) -> dict:
    src = tmp_path / f"src_{tag}.c"
    src.write_text(source, encoding="utf-8")
    proc = subprocess.run(
        [str(harness), str(CHALLENGES_DIR), cid, str(src)],
        capture_output=True, text=True, timeout=120,
    )
    assert proc.returncode == 0, proc.stderr[-1000:]
    out: dict = {"tests": []}
    for line in proc.stdout.splitlines():
        if line.startswith("STATUS="):
            out["status"] = line.split("=", 1)[1]
        elif line.startswith("PASSED="):
            out["passed_tests"] = int(line.split("=", 1)[1])
        elif line.startswith("TOTAL="):
            out["total_tests"] = int(line.split("=", 1)[1])
        elif line.startswith("EARNED="):
            out["earned_marks"] = float(line.split("=", 1)[1])
        elif line.startswith("WARNINGS="):
            out["has_warnings"] = line.split("=", 1)[1] == "1"
        elif line.startswith("TEST "):
            _t, _idx, status = line.split(" ", 2)
            out["tests"].append(status.strip())
    return out


def _api_submit(students, idx: int, cid: str, source: str) -> dict:
    client, csrf = students[idx % len(students)]
    r = client.post(
        f"/api/challenges/{cid}/submit",
        headers={"X-CSRF-Token": csrf},
        json={"source_code": source},
    )
    assert r.status_code == 200, (cid, r.status_code, r.text[:300])
    return r.json()


def _ws_pass_source() -> str:
    expected = (CHALLENGES_DIR / "experiment_01" / "Q01" / "tests" / "01.out").read_text()
    # norm_ws compares per-line normalized content with equal line counts:
    # keep the line structure, mangle only intra-line spacing.
    weird = "\n".join("   ".join(line.split()) for line in expected.splitlines()) + "\n"
    return (
        "#include <stdio.h>\n"
        f"int main(void){{fputs({json.dumps(weird)}, stdout); return 0;}}\n"
    )


def _exp12_reference() -> str:
    return (CHALLENGES_DIR / "experiment_12" / "Q01" / "reference.c").read_text()


def _fixtures() -> list[dict]:
    prime_nonzero = PRIME_C.rsplit("return 0;", 1)[0] + "return 3;" + PRIME_C.rsplit("return 0;", 1)[1]
    prime_warning = PRIME_C.replace("int n;", "int n; int unused_var = 42;", 1)
    ref12 = _exp12_reference()
    return [
        {"name": "wrong_answer", "cid": "EXP02-Q01", "expected": "FAILED",
         "source": '#include <stdio.h>\nint main(void){printf("Wrong\\n"); return 0;}\n'},
        {"name": "whitespace_norm_ws_pass", "cid": "EXP01-Q01", "expected": "ACCEPTED",
         "source": _ws_pass_source()},
        {"name": "whitespace_exact_fail", "cid": "EXP02-Q01", "expected": "FAILED",
         "source": (
             "#include <stdio.h>\n"
             "int main(void){double h,w; int a,b; if(scanf(\"%lf %lf %d %d\",&h,&w,&a,&b)!=4) return 1;\n"
             "if(h>=5.8&&h<=6.0&&w>=65.0&&w<=75.0&&a==1&&b==1) printf(\"Eligible \\n\");"
             "else printf(\"Not Eligible \\n\"); return 0;}\n"
         )},
        {"name": "float_tol_in", "cid": "EXP01-Q02", "expected": "ACCEPTED",
         "source": '#include <stdio.h>\nint main(void){printf("Track Area: 188.4 m^2\\nTiles Required: 189\\nTotal Cost: Rs. 2835\\n"); return 0;}\n'},
        {"name": "float_tol_out", "cid": "EXP01-Q02", "expected": "FAILED",
         "source": '#include <stdio.h>\nint main(void){printf("Track Area: 188.50 m^2\\nTiles Required: 189\\nTotal Cost: Rs. 2835\\n"); return 0;}\n'},
        {"name": "compile_error", "cid": "EXP04-Q02", "expected": "COMPILE_ERROR",
         "source": '#include <stdio.h>\nint main(void){ printf("hi") return 0; }\n'},
        {"name": "compile_warning_accepted", "cid": "EXP04-Q02", "expected": "ACCEPTED",
         "source": prime_warning},
        {"name": "nonzero_exit", "cid": "EXP04-Q02", "expected": None,
         "source": prime_nonzero},
        {"name": "signal_crash", "cid": "EXP04-Q02", "expected": None,
         "source": '#include <stdio.h>\nint main(void){ volatile int *p = (volatile int *)0; *p = 42; return 0; }\n'},
        {"name": "infinite_loop_tle", "cid": "EXP01-Q01", "expected": "FAILED",
         "source": 'int main(void){ for(;;){} return 0; }\n'},
        {"name": "output_overflow", "cid": "EXP01-Q01", "expected": "FAILED",
         "source": '#include <stdio.h>\nint main(void){ for(;;){ puts("OOOOOOOOOOOOOOOOOOOOOOOOOOOO"); } return 0; }\n'},
        {"name": "binary_nul_invalid_utf8", "cid": "EXP02-Q01", "expected": "FAILED",
         "source": '#include <stdio.h>\nint main(void){ const char b[11] = {\'E\',\'l\',\'i\',\'g\',\'i\',\'b\',\'l\',\'e\',0,(char)0xff,\'\\n\'}; fwrite(b,1,sizeof b,stdout); return 0; }\n'},
        {"name": "artifact_missing", "cid": "EXP12-Q01", "expected": "FAILED",
         "source": '#include <stdio.h>\nint main(void){printf("no file\\n"); return 0;}\n'},
        {"name": "artifact_wrong_content", "cid": "EXP12-Q01", "expected": "FAILED",
         "source": '#include <stdio.h>\nint main(void){FILE *f=fopen("encrypted.txt","w"); if(f){fputs("wrong",f); fclose(f);} return 0;}\n'},
        {"name": "artifact_trailing_newline", "cid": "EXP12-Q01", "expected": "FAILED",
         "source": ref12.replace("fputs(message, f1)", "(fputs(message, f1), fputc('\\n', f1))", 1)},
        {"name": "artifact_oversized", "cid": "EXP12-Q01", "expected": "FAILED",
         "source": '#include <stdio.h>\nint main(void){FILE *f=fopen("encrypted.txt","w"); if(!f) return 1; for(int i=0;i<70000;i++) fputc(\'A\',f); fclose(f); return 0;}\n'},
        # GCC-version divergence (recorded in the M14-A report): host
        # GCC 15 treats implicit declarations as errors, sandbox GCC 13
        # only warns — so this fixture is differential-equality only
        # (both host paths COMPILE_ERROR), while the in-sandbox artifact
        # rejection is covered by the hostile suite.
        {"name": "artifact_symlink", "cid": "EXP12-Q01", "expected": None,
         "source": '#include <unistd.h>\nint main(void){symlink("/etc/passwd", "encrypted.txt"); return 0;}\n'},
    ]


def test_m14a_differential_parity(tmp_path: Path):
    settings = _make_settings(tmp_path, enabled=frozenset({"EXP01-Q01", "EXP01-Q02", "EXP02-Q01", "EXP04-Q02", "EXP12-Q01"}))
    usernames = _seed_students(settings.db_path, 3)
    app = create_app(settings)
    students = _register_students(app, usernames)
    harness = _build_harness(tmp_path)

    report: dict = {"fixtures": []}
    for idx, fx in enumerate(_fixtures()):
        base = _baseline(harness, tmp_path, fx["name"], fx["cid"], fx["source"])
        api = _api_submit(students, idx, fx["cid"], fx["source"])
        api_core = {
            "status": api["status"],
            "passed_tests": api["passed_tests"],
            "total_tests": api["total_tests"],
            "earned_marks": api["earned_marks"],
            "has_warnings": api.get("has_warnings", False),
            "tests": [t["status"] for t in api.get("tests", [])],
        }
        assert api_core["status"] == base["status"], (fx["name"], base, api_core)
        assert api_core["passed_tests"] == base["passed_tests"], fx["name"]
        assert api_core["total_tests"] == base["total_tests"], fx["name"]
        assert abs(api_core["earned_marks"] - base["earned_marks"]) < 1e-9, fx["name"]
        # Representation difference (not a grading divergence): on
        # COMPILE_ERROR the CLI evaluator never populates per-test slots
        # (they remain enum-default PASS), while grade-batch returns [].
        # Overall status/passed/total/earned above are the parity contract.
        if base["status"] == "COMPILE_ERROR":
            assert api_core["tests"] == [], (fx["name"], api_core["tests"])
        else:
            assert api_core["tests"] == base["tests"], (fx["name"], base["tests"], api_core["tests"])
        if fx["name"] == "compile_warning_accepted":
            assert base["has_warnings"] is True and api_core["has_warnings"] is True
            assert fx["expected"] == api_core["status"]
        if fx["expected"] is not None:
            assert base["status"] == fx["expected"], (fx["name"], base)
        assert base["status"] != "INFRA_ERROR", fx["name"]
        report["fixtures"].append(
            {"name": fx["name"], "challenge": fx["cid"], "expected": fx["expected"],
             "baseline": base, "api": api_core, "match": True}
        )
    report_path = tmp_path / "differential_report.json"
    report_path.write_text(json.dumps(report, indent=2))
    assert json.loads(report_path.read_text())["fixtures"]
    print(f"\nM14-A differential: {len(report['fixtures'])} fixtures matched "
          f"(report: {report_path})")


def test_m14a_all21_api_accepted(tmp_path: Path):
    settings = _make_settings(tmp_path, enabled=None)
    _seed_students(settings.db_path, 3)
    app = create_app(settings)
    students = _register_students(app, [f"m14a_user{i}" for i in range(3)])

    bundles = sorted(CHALLENGES_DIR.glob("experiment_*/Q*"))
    assert len(bundles) == 21
    results = []
    for idx, bundle in enumerate(bundles):
        meta: dict[str, str] = {}
        for line in (bundle / "meta.cfg").read_text().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                meta[k.strip()] = v.strip()
        cid = meta["id"]
        client, csrf = students[idx % len(students)]
        r_get = client.get(f"/api/challenges/{cid}", headers={"X-CSRF-Token": csrf})
        assert r_get.status_code == 200, (cid, r_get.text[:200])
        # Leak checks that match the threat (source_note prose may mention
        # the words "reference.c" legitimately): no reference_solution /
        # hidden-expected keys anywhere in the JSON, no hidden test output
        # content (tests/02.out when it differs from the public sample),
        # and no host paths.
        def _all_keys(obj):
            if isinstance(obj, dict):
                for k, v in obj.items():
                    yield k
                    yield from _all_keys(v)
            elif isinstance(obj, list):
                for v in obj:
                    yield from _all_keys(v)

        keys = set(_all_keys(r_get.json()))
        assert "reference_solution" not in keys, cid
        assert "tests/01.out" not in r_get.text and "/job/" not in r_get.text, cid
        hidden02 = bundle / "tests" / "02.out"
        sample01 = bundle / "samples" / "01.out"
        if hidden02.exists():
            hidden_text = hidden02.read_text().strip()
            public_text = sample01.read_text().strip() if sample01.exists() else ""
            # Short outputs (e.g. "Fail") legitimately appear in problem
            # prose; only distinctive contents are a meaningful leak check.
            if len(hidden_text) >= 12 and hidden_text != public_text and hidden_text not in public_text:
                assert hidden_text not in r_get.text, cid
        reference = (bundle / meta["reference_solution"]).read_text()
        r = client.post(
            f"/api/challenges/{cid}/submit",
            headers={"X-CSRF-Token": csrf},
            json={"source_code": reference},
        )
        assert r.status_code == 200, (cid, r.text[:300])
        body = r.json()
        assert body["status"] == "ACCEPTED", (cid, body["status"], body.get("summary"))
        assert body["passed_tests"] == body["total_tests"], cid
        assert body["earned_marks"] == body["max_marks"], cid
        results.append({"challenge": cid, "passed": body["passed_tests"],
                        "total": body["total_tests"], "marks": body["earned_marks"]})
    total = sum(r["total"] for r in results)
    assert total == 112
    report_path = tmp_path / "all21_report.json"
    report_path.write_text(json.dumps({"results": results, "total_tests": total}, indent=2))
    print(f"\nM14-A all-21 API: 21/21 ACCEPTED, {total}/112 tests (report: {report_path})")
