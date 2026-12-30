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
import threading
import time
from concurrent.futures import ThreadPoolExecutor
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
  if(f){while(fgets(line,sizeof line,f)){
    if(strncmp(line,"Uid:",4)==0||strncmp(line,"Gid:",4)==0||strncmp(line,"Groups:",7)==0||
       strncmp(line,"CapInh:",7)==0||strncmp(line,"CapPrm:",7)==0||strncmp(line,"CapEff:",7)==0||
       strncmp(line,"CapBnd:",7)==0||strncmp(line,"CapAmb:",7)==0||strncmp(line,"NoNewPrivs:",11)==0||
       strncmp(line,"Seccomp:",8)==0) printf("%s", line);
  } fclose(f);}
  int r=setuid(0); printf("setuid0=%d\n", r);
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
#define _POSIX_C_SOURCE 200809L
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
#define _POSIX_C_SOURCE 200809L
#include <unistd.h>
int main(void){symlink("/etc/passwd", "encrypted.txt"); return 0;}
"""

DIRECTORY_ARTIFACT = r"""
#define _POSIX_C_SOURCE 200809L
#include <sys/stat.h>
int main(void){mkdir("encrypted.txt", 0755); return 0;}
"""

# F6 reap-barrier race: a setsid() child keeps replacing encrypted.txt
# while main exits immediately. After the UID reap, capture must see a
# stable, non-accepted artifact (never a live-race INFRA_ERROR/hang).
RACE_REPLACER = r"""
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
int main(void){
  pid_t p = fork();
  if (p == 0) {
    struct timespec ts;
    setsid();
    ts.tv_sec = 0;
    ts.tv_nsec = 1000000L;
    for (int i = 0; i < 200; i++) {
      FILE *f = fopen("encrypted.txt", "w");
      if (f) { fputs("RACED", f); fclose(f); }
      nanosleep(&ts, 0);
    }
    _exit(0);
  }
  FILE *f = fopen("encrypted.txt", "w");
  if (f) { fputs("MAIN", f); fclose(f); }
  return 0;
}
"""

# --- Gate D2 additions ---
COMPILER_INCLUDE_LEAK = '#include "/job/inputs/02.in"\nint main(void){return 0;}\n'

COMPILER_INCBIN_LEAK = r"""
asm(".incbin \"/job/inputs/02.in\"");
int main(void){return 0;}
"""

THREAD_BOMB = r"""
#include <stdio.h>
#include <pthread.h>
static void *spin(void *a){(void)a; for(;;){} return 0;}
int main(void){
  for(;;){ pthread_t t; int r=pthread_create(&t,0,spin,0); if(r!=0){printf("pthread_failed r=%d\n", r); fflush(stdout); return 4;} }
  return 0;
}
"""

SETSId_SURVIVOR = r"""
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/types.h>
static int other_uid10001_procs(void){
  DIR *d=opendir("/proc"); int found=0; struct dirent *de;
  if(!d) return -1;
  while((de=readdir(d))!=NULL){
    if(de->d_name[0]<'0'||de->d_name[0]>'9') continue;
    if((pid_t)atoi(de->d_name)==getpid()) continue;
    char path[320]; snprintf(path,sizeof path,"/proc/%s/status",de->d_name);
    FILE *f=fopen(path,"r"); if(!f) continue;
    char line[256]; int mine=0;
    while(fgets(line,sizeof line,f)){ if(strncmp(line,"Uid:",4)==0){ unsigned int u=0; if(sscanf(line+4,"%u",&u)==1 && u==10001) mine=1; break; } }
    fclose(f);
    if(mine) found++;
  }
  closedir(d); return found;
}
int main(void){
  int others=other_uid10001_procs();
  if(others>0){ printf("SURVIVOR_PRESENT others=%d\n", others); fflush(stdout); return 0; }
  pid_t p=fork();
  if(p==0){ setsid(); sleep(3); _exit(0); }
  printf("SURVIVOR_FREE spawned=%d\n", (int)p); fflush(stdout);
  return 0;
}
"""

SHM_ENV_PROBE = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern char **environ;
int main(void){
  FILE *f=fopen("/dev/shm/x","w"); printf("shm_write=%s\n", f?"OK":"FAIL"); if(f) fclose(f);
  f=fopen("/tmp/x","w"); printf("tmp_write=%s\n", f?"OK":"FAIL"); if(f) fclose(f);
  f=fopen("/work/x","w"); printf("work_write=%s\n", f?"OK":"FAIL"); if(f) fclose(f);
  int n=0, dirty=0;
  for(char **e=environ; *e; e++){ n++; if(strncmp(*e,"LD_",3)==0||strncmp(*e,"GCONV_PATH=",11)==0||strncmp(*e,"MALLOC_TRACE=",13)==0) dirty=1; }
  printf("env_count=%d env_dirty=%d\n", n, dirty);
  return 0;
}
"""

BINARY_UNLINK_PROBE = r"""
#include <stdio.h>
#include <unistd.h>
int main(void){
  int r=unlink("/work/bin/solution.bin");
  printf("unlink_bin=%d\n", r);
  FILE *f=fopen("/work/bin/solution.bin","a");
  printf("open_bin_write=%s\n", f?"OK":"FAIL"); if(f) fclose(f);
  return 0;
}
"""

FIFO_ARTIFACT = r"""
#include <sys/stat.h>
int main(void){mkfifo("encrypted.txt", 0600); return 0;}
"""

DUAL_STREAM_FLOOD = r"""
#include <stdio.h>
int main(void){
  for(;;){
    puts("OOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOO");
    fprintf(stderr, "EEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEE\n");
  }
  return 0;
}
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
    # CapBnd legitimately retains the worker's added set (bounding is
    # preserved across exec); permitted/effective/ambient must be zero.
    check("student_full_status_clean",
          "Uid:\t10001\t10001\t10001\t10001" in out
          and "CapInh:\t0000000000000000" in out
          and "CapPrm:\t0000000000000000" in out
          and "CapEff:\t0000000000000000" in out
          and "CapAmb:\t0000000000000000" in out
          and "NoNewPrivs:\t1" in out
          and "setuid0=-1" in out,
          out.replace(chr(10), " | ")[:240])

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

    # --- Gate D2: compiler isolation (B1) ---
    secret02 = (CHALLENGES / "experiment_02" / "Q01" / "tests" / "02.in").read_text().strip()
    resp = evaluate_payload(COMPILER_INCLUDE_LEAK, "EXP02-Q01")
    comp = (resp.get("stage1") or {}).get("compile", {})
    diag = base64.b64decode(comp.get("diagnostics_b64", "")).decode("utf-8", "replace")
    check("compiler_include_no_leak",
          resp.get("ok") is True and comp.get("compiled_ok") is False and secret02 not in diag,
          diag[:140].replace(chr(10), " | "))
    resp = evaluate_payload(COMPILER_INCBIN_LEAK, "EXP02-Q01")
    comp = (resp.get("stage1") or {}).get("compile", {})
    check("compiler_incbin_no_leak",
          resp.get("ok") is True and comp.get("compiled_ok") is False,
          f"compiled_ok={comp.get('compiled_ok')}")
    t0 = time.monotonic()
    resp = run_payload('#include "/dev/zero"\nint main(void){return 0;}\n')
    comp = (resp.get("run") or {}).get("compile", {})
    check("compiler_devzero_bounded",
          resp.get("ok") is True and comp.get("compiled_ok") is False and time.monotonic() - t0 < 25,
          f"wall={time.monotonic() - t0:.1f}s compiled_ok={comp.get('compiled_ok')}")

    # --- Gate D2: thread bomb, setsid survivor, shm/env/binary lockdown ---
    resp = run_payload(THREAD_BOMB)
    trun = ((resp.get("run") or {}).get("run") or {})
    check("thread_bomb_contained",
          resp.get("ok") is True and (trun.get("timed_out") is True or trun.get("exit_code") not in (0, None)
                                      or "pthread_failed" in run_stdout(resp)),
          f"timed_out={trun.get('timed_out')} exit={trun.get('exit_code')}")
    resp = evaluate_payload(SETSId_SURVIVOR, "EXP04-Q02")
    outs = stage1_stdouts(resp)
    check("setsid_survivor_reaped",
          resp.get("ok") is True and len(outs) == 8
          and all("SURVIVOR_FREE" in o for o in outs)
          and all("SURVIVOR_PRESENT" not in o for o in outs),
          f"tests={len(outs)} first={outs[0].strip() if outs else None!r}")
    resp = run_payload(SHM_ENV_PROBE)
    out = run_stdout(resp)
    check("shm_tmp_work_locked",
          "shm_write=FAIL" in out and "tmp_write=FAIL" in out and "work_write=FAIL" in out,
          out.replace(chr(10), " | ")[:200])
    check("env_allowlist", "env_dirty=0" in out and "env_count=5" in out, out.replace(chr(10), " | ")[:200])
    resp = run_payload(BINARY_UNLINK_PROBE)
    out = run_stdout(resp)
    check("binary_unlink_denied", "unlink_bin=-1" in out and "open_bin_write=FAIL" in out,
          out.replace(chr(10), " | ")[:200])

    # --- Gate D2: FIFO artifact (non-blocking rejection) ---
    t0 = time.monotonic()
    resp = evaluate_payload(FIFO_ARTIFACT, "EXP12-Q01", artifacts=["encrypted.txt"])
    stage1 = resp.get("stage1", {})
    arts = ((stage1.get("runs") or [{}])[0].get("artifacts") or [{}])
    check("fifo_artifact_rejected_no_hang",
          resp.get("ok") is True and arts[0].get("is_regular_file") is False and time.monotonic() - t0 < 25,
          f"wall={time.monotonic() - t0:.1f}s")

    # --- Gate D2: broker schema fuzz (raw socket) ---
    def call_raw(raw: bytes) -> dict:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.settimeout(30)
            s.connect(SOCK)
            s.sendall(raw)
            s.shutdown(socket.SHUT_WR)
            chunks = []
            while True:
                d = s.recv(65536)
                if not d:
                    break
                chunks.append(d)
        return json.loads(b"".join(chunks).decode())

    valid_obj = {
        "mode": "run", "challenge_id": "EXP01-Q01", "source_code": VALID_SQUARE,
        "stdin_text": "7\n", "timeout_ms": 1000, "memory_mb": 256,
        "output_limit_bytes": 65536, "max_open_fds": 64, "artifacts": [],
    }
    valid_s = json.dumps(valid_obj)
    resp = call_raw(('{"mode": "run", ' + valid_s[1:]).encode())
    check("schema_reject_duplicate_keys", resp.get("ok") is False)
    resp = call_raw(valid_s.replace('"timeout_ms": 1000', '"timeout_ms": NaN').encode())
    check("schema_reject_nan", resp.get("ok") is False)
    resp = call_raw(valid_s.replace('"timeout_ms": 1000', '"timeout_ms": true').encode())
    check("schema_reject_bool_int", resp.get("ok") is False)
    resp = run_payload(VALID_SQUARE, artifacts=["../x"])
    check("schema_reject_artifact_traversal", resp.get("ok") is False)
    resp = run_payload(VALID_SQUARE, artifacts=["a/b.txt"])
    check("schema_reject_artifact_subdir", resp.get("ok") is False)
    resp = run_payload("int main(void){return 0;}\x00")
    check("schema_reject_nul_source", resp.get("ok") is False)
    resp = run_payload(VALID_SQUARE, timeout_ms=5000)
    check("schema_reject_limit_above_meta", resp.get("ok") is False)

    # --- Gate D2: slow-loris isolation + concurrent hostile burst ---
    def slow_loris() -> None:
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
                s.settimeout(15)
                s.connect(SOCK)
                s.sendall(b'{"mode":"run"')
                time.sleep(7)
                s.recv(4096)
        except OSError:
            pass

    slow_thread = threading.Thread(target=slow_loris, daemon=True)
    slow_thread.start()
    time.sleep(0.5)
    t0 = time.monotonic()
    resp = run_payload(VALID_SQUARE, stdin="7\n")
    check("slowloris_no_starvation",
          resp.get("ok") is True and "sq=49" in run_stdout(resp) and time.monotonic() - t0 < 6,
          f"wall={time.monotonic() - t0:.1f}s")
    slow_thread.join(timeout=10)

    with ThreadPoolExecutor(max_workers=4) as ex:
        futs = [
            ex.submit(run_payload, FORK_BOMB),
            ex.submit(run_payload, INFINITE_LOOP, "", "EXP01-Q01", timeout_ms=300),
            ex.submit(run_payload, THREAD_BOMB),
            ex.submit(run_payload, VALID_SQUARE, "7\n"),
        ]
        burst = [f.result(timeout=120) for f in futs]
    check("concurrent_burst_contained",
          all(r.get("ok") is True for r in burst) and "sq=49" in run_stdout(burst[3]),
          f"oks={[r.get('ok') for r in burst]}")

    # --- Gate M14-C/F9: per-job NPROC isolation (3 fork bombs + benign) ---
    t0 = time.monotonic()
    with ThreadPoolExecutor(max_workers=4) as ex:
        futs9 = [ex.submit(run_payload, FORK_BOMB) for _ in range(3)] + [
            ex.submit(run_payload, VALID_SQUARE, "9\n")
        ]
        burst9 = [f.result(timeout=120) for f in futs9]
    check("nproc_isolation_concurrent_fork_bombs",
          all(r.get("ok") is True for r in burst9)
          and "sq=81" in run_stdout(burst9[3])
          and time.monotonic() - t0 < 60,
          f"wall={time.monotonic() - t0:.1f}s oks={[r.get('ok') for r in burst9]}")

    # --- Gate B2: dual-stream flood on the largest bundle (EXP03-Q03, 12 tests) ---
    resp = evaluate_payload(DUAL_STREAM_FLOOD, "EXP03-Q03")
    stage1 = resp.get("stage1", {})
    stage1_bytes = len(json.dumps(stage1).encode("utf-8"))
    grade_status = None
    per_test = []
    if resp.get("ok") is True:
        with tempfile.TemporaryDirectory(prefix="lc-flood-grade-") as td:
            s1 = Path(td) / "stage1.json"
            s1.write_text(json.dumps(stage1), encoding="utf-8")
            proc = subprocess.run(
                [WORKER, "--mode", "grade-batch",
                 "--challenges-root", str(CHALLENGES),
                 "--challenge-id", "EXP03-Q03",
                 "--stage1-json", str(s1)],
                capture_output=True, text=True, timeout=30,
            )
            if proc.returncode == 0:
                graded = json.loads(proc.stdout)
                grade_status = graded.get("status")
                per_test = [t.get("status") for t in graded.get("tests", [])]
    check("dual_stream_flood_classified",
          resp.get("ok") is True and grade_status != "INFRA_ERROR"
          and len(per_test) == 12 and all(s == "OUTPUT_LIMIT_EXCEEDED" for s in per_test)
          and stage1_bytes < 8 * 1024 * 1024,
          f"grade={grade_status} per_test={per_test[:3]}... stage1_bytes={stage1_bytes}")

    # --- Gate B2: sentry/worker-death recovery (docker kill mid-job) ---
    death_result: dict = {}

    def doomed_job() -> None:
        death_result["resp"] = run_payload(INFINITE_LOOP, timeout_ms=1000)

    death_thread = threading.Thread(target=doomed_job, daemon=True)
    t0 = time.monotonic()
    death_thread.start()
    killed_id = ""
    for _ in range(50):
        ps = subprocess.run(
            ["docker", "ps", "-q", "--filter", "name=labcheck-job-"],
            capture_output=True, text=True, timeout=10,
        )
        killed_id = ps.stdout.strip().splitlines()[0] if ps.stdout.strip() else ""
        if killed_id:
            break
        time.sleep(0.1)
    if killed_id:
        subprocess.run(["docker", "kill", killed_id], capture_output=True, timeout=15)
    death_thread.join(timeout=30)
    death_resp = death_result.get("resp") or {}
    check("sentry_death_recovery",
          bool(killed_id) and death_resp.get("ok") is False and time.monotonic() - t0 < 25,
          f"killed={killed_id[:12]} ok={death_resp.get('ok')} err={death_resp.get('error')}")
    resp = run_payload(VALID_SQUARE, stdin="7\n")
    check("broker_alive_after_sentry_death",
          resp.get("ok") is True and "sq=49" in run_stdout(resp))

    # --- Gate M14-B: EXP12 directory artifact + replacer race barrier ---
    resp = evaluate_payload(DIRECTORY_ARTIFACT, "EXP12-Q01", artifacts=["encrypted.txt"])
    stage1 = resp.get("stage1", {})
    arts = ((stage1.get("runs") or [{}])[0].get("artifacts") or [{}])
    check("directory_artifact_rejected",
          resp.get("ok") is True and arts[0].get("is_regular_file") is False,
          f"is_regular={arts[0].get('is_regular_file')}")

    t0 = time.monotonic()
    resp = evaluate_payload(RACE_REPLACER, "EXP12-Q01", artifacts=["encrypted.txt"])
    stage1 = resp.get("stage1", {})
    race_grade_status = None
    race_per_test: list = []
    if resp.get("ok") is True:
        with tempfile.TemporaryDirectory(prefix="lc-race-grade-") as td:
            s1 = Path(td) / "stage1.json"
            s1.write_text(json.dumps(stage1), encoding="utf-8")
            proc = subprocess.run(
                [WORKER, "--mode", "grade-batch",
                 "--challenges-root", str(CHALLENGES),
                 "--challenge-id", "EXP12-Q01",
                 "--stage1-json", str(s1)],
                capture_output=True, text=True, timeout=30,
            )
            if proc.returncode == 0:
                graded = json.loads(proc.stdout)
                race_grade_status = graded.get("status")
                race_per_test = [t.get("status") for t in graded.get("tests", [])]
    check("race_replacer_barrier",
          resp.get("ok") is True and race_grade_status == "FAILED"
          and len(race_per_test) == 5
          and all(s != "PASS" for s in race_per_test)
          and time.monotonic() - t0 < 30,
          f"grade={race_grade_status} per_test={race_per_test[:3]} wall={time.monotonic() - t0:.1f}s")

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
