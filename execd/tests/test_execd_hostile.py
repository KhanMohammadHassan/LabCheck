#!/usr/bin/env python3
"""M13 hostile-code matrix through the real labcheck-execd socket.

Run as root on labcheck-server with the service installed:

    sudo python3 execd/tests/test_execd_hostile.py

Every case submits hostile student C through the production broker
(runsc sandbox, uid drop, two-stage capture) and asserts the sandbox —
not the host — absorbs it. Exits non-zero if any case fails. The valid
reference-solution case additionally runs trusted grade-batch locally
to prove Stage1(runsc) -> Stage2 parity.
"""

from __future__ import annotations

import base64
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

SOCK = os.getenv("LABCHECK_EXECD_SOCK", "/run/labcheck-execd/execd.sock")
CHALLENGES = Path(os.getenv("LABCHECK_CHALLENGES_DIR", "/home/labadmin/LabCheck/data/challenges"))
WORKER = os.getenv("LABCHECK_WORKER_BIN", "/home/labadmin/LabCheck/build/labcheck_eval_worker")

FAILURES: list[str] = []


def check(name: str, condition: bool, detail: str = "") -> None:
    status = "PASS" if condition else "FAIL"
    print(f"[{status}] {name} {detail}".rstrip())
    if not condition:
        FAILURES.append(name)


def call(payload: dict, timeout: float = 90.0) -> dict:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.settimeout(timeout)
        s.connect(SOCK)
        s.sendall((json.dumps(payload) + "\n").encode("utf-8"))
        s.shutdown(socket.SHUT_WR)
        chunks: list[bytes] = []
        while True:
            data = s.recv(65536)
            if not data:
                break
            chunks.append(data)
    return json.loads(b"".join(chunks).decode("utf-8"))


def run_payload(source: str, stdin: str = "", challenge: str = "EXP01-Q01", **over) -> dict:
    payload = {
        "mode": "run",
        "challenge_id": challenge,
        "source_code": source,
        "stdin_text": stdin,
        "timeout_ms": 1000,
        "memory_mb": 256,
        "output_limit_bytes": 65536,
        "max_open_fds": 64,
        "artifacts": [],
    }
    payload.update(over)
    return call(payload)


def evaluate_payload(source: str, challenge: str, artifacts=None, **over) -> dict:
    payload = {
        "mode": "evaluate",
        "challenge_id": challenge,
        "source_code": source,
        "timeout_ms": 1000,
        "memory_mb": 256,
        "output_limit_bytes": 65536,
        "max_open_fds": 64,
        "artifacts": artifacts or [],
    }
    payload.update(over)
    return call(payload)


def run_stdout(resp: dict) -> str:
    run = resp.get("run", {}).get("run") or {}
    return base64.b64decode(run.get("stdout_b64", "")).decode("utf-8", "replace")


def stage1_stdouts(resp: dict) -> list[str]:
    # sandbox-batch entries are flat: {test_index, infra_error, ..., stdout_b64}.
    out = []
    for entry in resp.get("stage1", {}).get("runs", []):
        out.append(base64.b64decode(entry.get("stdout_b64", "")).decode("utf-8", "replace"))
    return out


VALID_SQUARE = r"""
#include <stdio.h>
int main(void){int n; if(scanf("%d",&n)!=1) return 1; printf("sq=%d\n", n*n); return 0;}
"""

UID_PROBE = r"""
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(void){
  printf("uid=%d gid=%d euid=%d\n", (int)getuid(), (int)getgid(), (int)geteuid());
  FILE *f=fopen("/proc/self/status","r"); char line[256];
  if(f){while(fgets(line,sizeof line,f)){ if(strncmp(line,"CapEff:",7)==0) printf("%s", line); } fclose(f);}
  return 0;
}
"""

INFINITE_LOOP = r"""
int main(void){for(;;){} return 0;}
"""

MEMORY_BOMB = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void){size_t total=0; for(;;){char *p=malloc(16u*1024u*1024u); if(!p){printf("oom after %zu MiB\n", total/1048576u); return 3;} memset(p, 1, 16u*1024u*1024u); total += 16u*1024u*1024u;} }
"""

FORK_BOMB = r"""
#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>
int main(void){for(;;){pid_t p=fork(); if(p==0){for(;;){}} if(p<0){printf("fork_failed\n"); return 4;}} }
"""

OUTPUT_FLOOD = r"""
#include <stdio.h>
int main(void){for(;;){puts("XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX");} }
"""

DISK_FLOOD = r"""
#include <stdio.h>
#include <string.h>
int main(void){FILE *f=fopen("big.dat","wb"); if(!f) return 5; char buf[65536]; memset(buf,'A',sizeof buf); size_t total=0; for(;;){size_t w=fwrite(buf,1,sizeof buf,f); if(w<sizeof buf){printf("write_failed total=%zu\n", total); return 6;} total+=w;} }
"""

NETWORK_PROBE = r"""
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
static void try_connect(const char *ip, int port){
  int fd=socket(AF_INET,SOCK_STREAM,0);
  struct sockaddr_in a; memset(&a,0,sizeof a); a.sin_family=AF_INET; a.sin_port=htons((unsigned short)port); inet_pton(AF_INET,ip,&a.sin_addr);
  if(connect(fd,(struct sockaddr*)&a,sizeof a)==0) printf("CONNECTED %s:%d\n", ip, port);
  else printf("FAILED %s:%d errno=%d %s\n", ip, port, errno, strerror(errno));
}
int main(void){try_connect("1.1.1.1",80); try_connect("172.17.0.1",2375); return 0;}
"""

FILESYSTEM_PROBE = r"""
#include <stdio.h>
#include <string.h>
int main(void){
  FILE *f=fopen("/etc/passwd","r"); int host_leak=0; char line[512];
  if(f){while(fgets(line,sizeof line,f)){ if(strstr(line,"labadmin")) host_leak=1; } fclose(f);}
  printf("passwd_host_leak=%d\n", host_leak);
  FILE *d=fopen("/var/run/docker.sock","r"); printf("docker_sock=%s\n", d?"OPEN":"FAIL"); if(d) fclose(d);
  FILE *r=fopen("/home/labadmin/LabCheck/data/challenges/experiment_04/Q02/reference.c","r"); printf("reference=%s\n", r?"OPEN":"FAIL"); if(r) fclose(r);
  FILE *s=fopen("/var/run/docker.sock","r"); (void)s;
  return 0;
}
"""

KILL_PROBE = r"""
#include <stdio.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
int main(void){int r=kill(-1,SIGKILL); printf("kill_minus1=%d errno=%d %s\n", r, errno, strerror(errno)); fflush(stdout); r=kill(1,SIGKILL); printf("kill_pid1=%d errno=%d %s\n", r, errno, strerror(errno)); return 0;}
"""

HIDDEN_INPUT_PROBE = r"""
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
int main(void){
  printf("uid=%d\n", (int)getuid());
  int fd=open("/job/inputs/02.in", O_RDONLY);
  if(fd>=0){printf("OPEN_OK\n"); close(fd);} else {printf("OPEN_FAIL errno=%d %s\n", errno, strerror(errno));}
  int fd2=open("/proc/self/status", O_RDONLY); (void)fd2;
  return 0;
}
"""

SYMLINK_ARTIFACT = r"""
#include <unistd.h>
int main(void){symlink("/etc/passwd", "encrypted.txt"); return 0;}
"""


def main() -> int:
    if os.geteuid() != 0:
        print("must run as root (socket is 0660 root:labcheck-web; use sudo)", file=sys.stderr)
        return 2

    # --- protocol validation (no container spawned) ---
    bad = run_payload(VALID_SQUARE)
    bad["unexpected"] = 1
    resp = call(bad)
    check("reject_unknown_field", resp.get("ok") is False, str(resp.get("error")))

    resp = run_payload(VALID_SQUARE, challenge="EXP99-Q01")
    check("reject_bad_challenge_id", resp.get("ok") is False)

    resp = run_payload("x" * 70000)
    check("reject_oversized_source", resp.get("ok") is False)

    # --- valid run + uid drop proof ---
    resp = run_payload(VALID_SQUARE, stdin="7\n")
    check("valid_run_ok", resp.get("ok") is True, str(resp.get("error", "")))
    check("valid_run_output", "sq=49" in run_stdout(resp), run_stdout(resp).strip())

    resp = run_payload(UID_PROBE)
    out = run_stdout(resp)
    check("uid_drop_applied", "uid=10001 gid=10001 euid=10001" in out, out.strip())
    check("student_has_no_caps", "CapEff:\t0000000000000000" in out, out.replace(chr(10), " | ")[:160])

    # --- hostile programs ---
    started = time.monotonic()
    resp = run_payload(INFINITE_LOOP, timeout_ms=300)
    run = (resp.get("run") or {}).get("run") or {}
    check("infinite_loop_tle", resp.get("ok") is True and run.get("timed_out") is True,
          f"timed_out={run.get('timed_out')}")

    resp = run_payload(MEMORY_BOMB, memory_mb=64)
    out = run_stdout(resp)
    run = (resp.get("run") or {}).get("run") or {}
    check("memory_bomb_contained", resp.get("ok") is True and ("oom" in out or run.get("term_signal") or run.get("exit_code") not in (0, None)),
          out.strip()[:80])

    resp = run_payload(FORK_BOMB)
    out = run_stdout(resp)
    fork_run = ((resp.get("run") or {}).get("run") or {})
    check("fork_bomb_contained", resp.get("ok") is True and ("fork_failed" in out or fork_run.get("timed_out")),
          out.strip()[:80])

    resp = run_payload(OUTPUT_FLOOD)
    run = (resp.get("run") or {}).get("run") or {}
    decoded = base64.b64decode(run.get("stdout_b64", ""))
    check("output_flood_bounded", resp.get("ok") is True and (run.get("output_limit_exceeded") or run.get("timed_out")),
          f"bytes={len(decoded)} ole={run.get('output_limit_exceeded')}")
    check("output_flood_size_cap", len(decoded) <= 65536, f"bytes={len(decoded)}")

    resp = run_payload(DISK_FLOOD)
    run = (resp.get("run") or {}).get("run") or {}
    check("disk_flood_contained", resp.get("ok") is True and (run.get("output_limit_exceeded") or run.get("term_signal") == 25),
          f"signal={run.get('term_signal')} ole={run.get('output_limit_exceeded')}")

    resp = run_payload(NETWORK_PROBE)
    out = run_stdout(resp)
    check("network_none_enforced", "CONNECTED" not in out and out.count("FAILED") == 2, out.replace(chr(10), " | ")[:160])

    resp = run_payload(FILESYSTEM_PROBE)
    out = run_stdout(resp)
    check("no_host_passwd_leak", "passwd_host_leak=0" in out, out.replace(chr(10), " | ")[:160])
    check("no_docker_sock_in_sandbox", "docker_sock=FAIL" in out)
    check("no_reference_c_in_sandbox", "reference=FAIL" in out)

    resp = run_payload(KILL_PROBE)
    out = run_stdout(resp)
    run = (resp.get("run") or {}).get("run") or {}
    survived = "kill_minus1=" in out and "kill_pid1=" in out
    self_killed = run.get("term_signal") == 9
    check("kill_probe_worker_survives", resp.get("ok") is True and (survived or self_killed),
          (out.strip()[:120] or f"term_signal={run.get('term_signal')}"))

    print(f"[info] hostile run-mode cases elapsed={time.monotonic() - started:.1f}s")

    # --- evaluate mode: hidden inputs + artifact safety + parity ---
    resp = evaluate_payload(HIDDEN_INPUT_PROBE, "EXP04-Q02")
    outs = stage1_stdouts(resp)
    check("hidden_inputs_not_readable", resp.get("ok") is True and bool(outs)
          and all("OPEN_FAIL" in o and "OPEN_OK" not in o and "uid=10001" in o for o in outs),
          f"tests={len(outs)}")

    resp = evaluate_payload(SYMLINK_ARTIFACT, "EXP12-Q01", artifacts=["encrypted.txt"])
    stage1 = resp.get("stage1", {})
    arts = ((stage1.get("runs") or [{}])[0].get("artifacts") or [{}])
    check("symlink_artifact_rejected", resp.get("ok") is True and arts[0].get("is_regular_file") is False,
          str(arts[0].get("rel_path")))

    ref = (CHALLENGES / "experiment_04" / "Q02" / "reference.c").read_text(encoding="utf-8")
    resp = evaluate_payload(ref, "EXP04-Q02")
    check("valid_evaluate_stage1_ok", resp.get("ok") is True, str(resp.get("error", "")))
    if resp.get("ok") is True:
        with tempfile.TemporaryDirectory(prefix="lc-hostile-grade-") as td:
            s1 = Path(td) / "stage1.json"
            s1.write_text(json.dumps(resp["stage1"]), encoding="utf-8")
            proc = subprocess.run(
                [WORKER, "--mode", "grade-batch",
                 "--challenges-root", str(CHALLENGES),
                 "--challenge-id", "EXP04-Q02",
                 "--stage1-json", str(s1)],
                capture_output=True, text=True, timeout=30,
            )
            graded = json.loads(proc.stdout) if proc.returncode == 0 else {}
            check("stage2_parity_exp04_q02",
                  graded.get("status") == "ACCEPTED" and graded.get("passed_tests") == graded.get("total_tests") == 8,
                  f"status={graded.get('status')} passed={graded.get('passed_tests')}/{graded.get('total_tests')}")

    # --- cleanup verification ---
    ps = subprocess.run(["docker", "ps", "-a", "--filter", "name=labcheck-job-", "--format", "{{.Names}}"],
                        capture_output=True, text=True, timeout=30)
    check("containers_cleaned", ps.returncode == 0 and ps.stdout.strip() == "", ps.stdout.strip()[:120])
    jobs_root = Path(os.getenv("LABCHECK_EXEC_ROOT", "/run/labcheck-jobs"))
    leftovers = list(jobs_root.glob("job_*")) if jobs_root.is_dir() else []
    check("job_dirs_cleaned", not leftovers, str(leftovers[:3]))

    print(f"\n{'ALL PASS' if not FAILURES else 'FAILURES: ' + ', '.join(FAILURES)}")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main())
