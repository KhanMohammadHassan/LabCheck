# 2. Verified Baseline and Last Known Current State

**Important:** These are last-known facts from the owner/previous debugging session. Re-check every item on the live VM before acting.

## 2.1 Machine

- Hyper-V Ubuntu VM hostname: `labcheck-server`.
- Ubuntu Server 26.04.1 LTS reported.
- User: `labadmin`.
- VM resources last reported: 6 vCPUs, 8 GB assigned RAM (about 7.2 GiB visible), 4 GiB swap, 60 GB virtual disk; root filesystem previously had about 18–19 GB free.
- Hyper-V Default Switch DHCP. Last known VM IP was `172.21.106.222`; it can change. Run `hostname -I` and use the non-Docker interface address.
- SSH key authentication has been configured from Windows and Antigravity reported it was downloading its remote server. Verify actual Antigravity connection state.
- Do not include or repeat passwords. Use SSH key/agent.

## 2.2 Repository / C engine

- Git repository: `https://github.com/KhanMohammadHassan/LabCheck`
- Clone: `/home/labadmin/LabCheck`
- C11/POSIX project, GCC, Makefile.
- Prior full regression result: 53/53 unit tests, 21/21 challenge bundles, 112/112 evaluation cases.
- Key source components historically identified: `src/challenge.c`, `src/compiler.c`, `src/process_runner.c`, `src/evaluator.c`, plus `src/storage.c`, `src/editor.c`, `src/ui.c`, `src/app.c`, `src/main.c` and `include/`.
- The original CLI uses ncurses and Vim. Do not use its UI as the new web UI.
- A core-dump/Apport timing issue was previously fixed by disabling `apport.service` and setting `kernel.core_pattern=core` through `/etc/sysctl.d/99-labcheck-core-pattern.conf`; the runner suite then passed. Recheck before changing host configuration.

Before work, record:
```bash
hostnamectl
hostname -I
free -h
df -h /
nproc
cd /home/labadmin/LabCheck && git status --short --branch && git log -5 --oneline
cd /home/labadmin/LabCheck && find . -maxdepth 3 -type f | sort | head -400
```

Then inspect `Makefile`, `.gitignore`, `Dockerfile`, `.dockerignore`, all relevant headers, worker/evaluator code, tests, challenge data, and whether the canonical academic inventory exists. Do not assume the historic state is current.

## 2.3 Docker / ttyd proof of concept

- Docker CE installed and daemon previously active.
- `labcheck:local` image built from the project Dockerfile, with Ubuntu 24.04 base, GCC/Vim/ncurses and student UID 10001.
- Container test succeeded interactively with a real TTY; user verified challenge navigation and Vim.
- Existing root-owned `/usr/local/bin/labcheck-session-launcher` and systemd template `/etc/systemd/system/labcheck-session@.service` were observed.
- `ttyd` 1.7.7 supports `--base-path`; two demo sessions were stopped and their env files removed. Last inspection showed `/etc/labcheck/sessions/` empty and ports 7681–7699 unused.
- Dynamic `ttyd` session controller/sudoers rule was proposed in chat but was **not confirmed installed**. Check before touching. Do not build it as product architecture.
- If a `labcheck-sessionctl` or `/etc/sudoers.d/labcheck-web-sessionctl` exists, audit it, preserve evidence, and remove it only with a safe change plan. It is obsolete under Option B, but don't assume it's present.

## 2.4 Portal skeleton

- Runtime directory: `/opt/labcheck-portal`.
- Service account: `labcheck-web`, system account with nologin shell; does not belong to Docker group according to last inspection.
- Python 3.14.4, FastAPI 0.168.0, Uvicorn 0.56.0 in `/opt/labcheck-portal/venv`.
- Files: `/opt/labcheck-portal/app/main.py`, `/opt/labcheck-portal/static/index.html`.
- FastAPI service: `labcheck-portal.service`, last seen active, Uvicorn bound to `127.0.0.1:8000`, one worker.
- API `GET /api/health` returned status `ok`, service `LabCheck Portal`, stage `beta-prototype`, 12 experiments, 21 challenges, 112 evaluation cases.
- Nginx 1.28.3 active; site `/etc/nginx/sites-available/labcheck-portal`; proxy from port 80 to loopback 8000. Nginx config includes `/etc/nginx/labcheck-sessions/*.conf` from an earlier terminal experiment. Inspect and simplify when the new static architecture is ready.
- User verified the homepage in Chrome through Windows SSH tunnel `ssh -N -L 8080:127.0.0.1:80 labadmin@<CURRENT_VM_IP>`; screenshot showed the LabCheck landing page and health indicator.
- Portal is a prototype only. No authentication, DB, browser editor, worker, execution broker, or full product flow was verified.
- Portal access has been through SSH tunnel only. No confirmed public domain, HTTPS, Cloudflare Tunnel, or public ingress.

## 2.5 Important development/deployment direction

The Technical LLM recommends developing the portal inside the repository, e.g. `/home/labadmin/LabCheck/portal/`, and syncing to `/opt/labcheck-portal` using a deterministic deployment script. Prefer this to editing an untracked runtime tree directly. Build frontend assets off-VM and commit pinned static vendor bundles/checksums. Do not add Node/npm to the server without a documented need and approval.

## 2.6 Baseline command (verify Makefile targets first)

Historic baseline command:
```bash
cd /home/labadmin/LabCheck
make clean
make headers-check
make all
make verify-challenges
make test
./build/verify_challenges
```

Expected last-known outcomes: 53/53 tests, 21/21 bundles, 112/112 cases. Verify `make clean` behavior before running; never remove user data or generated artifacts blindly. Re-run after changes and save output in a dated evidence file.
