# 2. Verified Current State (Last Known)

**Snapshot date:** 12 December 2026  
**Important:** Treat this as the last verified state from the conversation. Re-run checks before changing the machine.

## 2.1 Developer workstation and VM

### Windows host

- Windows 11 Pro.
- Hyper-V enabled.
- Primary PC: Intel Core i5-12600K, 32 GB DDR5 RAM, Zotac RTX 3070 8 GB, 1 TB NVMe plus 1 TB HDD.
- The Ubuntu VM is dedicated to LabCheck hosting and experimentation.

### Ubuntu VM

- Hostname: `labcheck-server`.
- Ubuntu Server 26.04.1 LTS (reported during installation).
- Main Linux user: `labadmin`.
- VM name in Hyper-V: `LabCheck-Ubuntu`.
- Generation 2 VM; 60 GB virtual disk.
- Last reported RAM: 8 GB assigned; earlier CPU allocation was increased from 4 to 6 vCPUs. Re-verify current VM settings.
- Network: Hyper-V Default Switch with DHCP. The VM IP changes.
- Last known VM IP: `172.21.106.222`.
- `172.17.0.1` is a Docker bridge address, not the Windows-to-VM SSH target.
- Last known root filesystem availability: approximately 18.7–19 GB free; re-check before large builds.

Do not hard-code the old VM IP. In Ubuntu, run `hostname -I` and use the current non-Docker VM address. SSH forwarding commands are run in Windows PowerShell, not inside the Ubuntu shell.

Example Windows PowerShell connection:

```powershell
ssh labadmin@<CURRENT_VM_IP>
```

Example private portal tunnel:

```powershell
ssh -N -L 8080:127.0.0.1:80 labadmin@<CURRENT_VM_IP>
```

Then open `http://127.0.0.1:8080` in the Windows browser. Keep the tunnel process running while using the site.

## 2.2 Repository and validation

- GitHub repository: `https://github.com/KhanMohammadHassan/LabCheck`.
- VM clone path: `/home/labadmin/LabCheck`.
- Build system: Makefile; expected executable `build/labcheck`; verifier `build/verify_challenges`.
- Project language: C11/POSIX.
- Runtime dependencies include GCC, Vim, ncurses, and math library (`-lm`).

### Last successful validation

A full validation command was run after fixing an Ubuntu core-dump timing issue:

```bash
make test && ./build/verify_challenges && git status --short
```

Last reported results:

- Unit tests: 53/53 passed across nine suites.
- Challenge verifier: 21/21 bundles accepted.
- Evaluation cases: 112/112 passed.
- `git status --short` printed no changes at that point in the workflow.

Earlier, two runner tests failed because Ubuntu's Apport core-dump pipe delayed SIGSEGV process reaping beyond a one-second timeout. The issue was fixed by disabling Apport and setting `kernel.core_pattern=core` via `/etc/sysctl.d/99-labcheck-core-pattern.conf`. The runner suite then passed 7/7. Do not revert this system setting without understanding the test behavior.

Re-run the test suite before and after material changes; do not rely on these historic results as current test evidence.

## 2.3 Docker image and student container

- Docker CE/CLI/containerd/buildx/Compose plugin installed from the official Docker Ubuntu repository.
- Docker daemon active.
- Image built locally as `labcheck:local` from `/home/labadmin/LabCheck/Dockerfile` (verify the file still exists and its current contents).
- Docker image base was `ubuntu:24.04`.
- Image installs build-essential, libncurses-dev, Vim, and CA certificates.
- Container user: `student`, UID 10001.
- App path inside image: `/opt/labcheck`.
- App command: `/opt/labcheck/build/labcheck`.
- App requires a real TTY, at least 80x24 terminal, GCC, Vim, and writable `user_data`.
- The app rejects root execution and checks stdin/stdout are TTYs.

A manual `docker run -it` test successfully started LabCheck inside the container. `tty` returned `/dev/pts/0`, `stty size` showed 51 rows x 102 columns, and the user verified challenge navigation, Vim launch, and quit behavior.

### Existing container restrictions in the session launcher

The root-owned launcher `/usr/local/bin/labcheck-session-launcher` currently runs a container with:

- `--rm -it`
- `--network none`
- `--memory=768m`
- `--memory-swap=768m`
- `--cpus=1`
- `--pids-limit=64`
- `--cap-drop=ALL`
- `--security-opt=no-new-privileges`
- `--read-only`
- `--ulimit core=0`
- 64 MB tmpfs `/tmp`, 32 MB tmpfs `/home/student`, 64 MB tmpfs `/opt/labcheck/user_data`
- `TERM=xterm-256color`
- image `labcheck:local`

These are useful resource and privilege restrictions, but **they do not make Docker a strong security sandbox for hostile code**. Docker shares the host kernel. A stronger isolation/runtime and threat review are required before untrusted students can execute arbitrary C code from a public service.

### Data persistence issue

The current launcher mounts `/opt/labcheck/user_data` as tmpfs. This means work/progress written there is ephemeral and may be lost when the container is removed. A full product needs a deliberate durable persistence design (for example, per-account source/attempt records in a database plus controlled per-session workspace storage). Do not silently persist untrusted files in a shared writable directory.

## 2.4 ttyd and session lifecycle

- ttyd version: 1.7.7.
- ttyd supports `-b/--base-path`, `-i/--interface`, `-p/--port`, `-W/--writable`, `-m/--max-clients`, and `-o/--once`.
- ttyd must bind to loopback (`-i lo`) behind Nginx; do not bind student terminals directly to a public interface.
- The default package `ttyd.service` was disabled because it launched a generic login prompt on port 7681 and conflicted with the intended LabCheck terminal.
- A manual test showed that closing Student A's browser caused its one-client ttyd instance to exit, the systemd service to become inactive, and its `--rm` container to disappear. Student B remained active. This verified that a disconnect could terminate one session without killing another.

### Session scripts and template

Root-owned launcher exists:

`/usr/local/bin/labcheck-session-launcher`

It validates session IDs against `[a-z0-9][a-z0-9_-]{0,31}` and invokes the restricted Docker command described above. Inspect its current contents before modifying it.

Systemd template exists:

`/etc/systemd/system/labcheck-session@.service`

Last observed content:

```ini
[Unit]
Description=LabCheck Student Session %i
Requires=docker.service
After=docker.service

[Service]
Type=simple
EnvironmentFile=/etc/labcheck/sessions/%i.env

ExecStart=/usr/bin/ttyd -i lo -p ${PORT} -b ${BASE_PATH} -W -m 1 -o -t fontSize=16 -t titleFixed=LabCheck /usr/local/bin/labcheck-session-launcher %i

ExecStopPost=-/usr/bin/docker rm -f labcheck-%i

Restart=no
TimeoutStopSec=20
KillMode=control-group

[Install]
WantedBy=multi-user.target
```

The template requires per-session environment files containing `PORT` and `BASE_PATH`.

Session config directory: `/etc/labcheck/sessions/`.  
Last observed: empty after `demo-a.env` and `demo-b.env` were removed.

Last observed listeners: no listener on ports 7681–7699 at the time of inspection.

The session template was reloaded by `systemctl daemon-reload`. It is not evidence that a dynamic session manager exists.

**Not installed/verified:** `/usr/local/sbin/labcheck-sessionctl` and `/etc/sudoers.d/labcheck-web-sessionctl`. A proposed script and broad sudoers rule were drafted in chat but the owner interrupted before executing them. Do not assume they exist. Do not blindly install the old proposed wildcard sudoers rule; see security rules.

## 2.5 Portal foundation

Portal directory:

`/opt/labcheck-portal`

Dedicated service account:

- Username/group: `labcheck-web`.
- System account, nologin shell.
- Owns `/opt/labcheck-portal`.
- Does not belong to the Docker group.

Runtime installed:

- Python 3.14.4 (last reported).
- FastAPI 0.168.0.
- Uvicorn 0.56.0.
- Nginx 1.28.3.

Virtual environment:

`/opt/labcheck-portal/venv`

Application files created:

- `/opt/labcheck-portal/app/main.py`
- `/opt/labcheck-portal/static/index.html`

The FastAPI application exposes:

- `GET /` returns `static/index.html`.
- `GET /api/health` returns service status and the known counts (12 experiments, 21 challenges, 112 evaluation cases).
- Static files are mounted at `/static`.
- API docs/OpenAPI endpoints are disabled in the initial prototype.

Systemd service:

`/etc/systemd/system/labcheck-portal.service`

Last observed command:

```ini
ExecStart=/opt/labcheck-portal/venv/bin/uvicorn app.main:app --host 127.0.0.1 --port 8000 --workers 1
```

Service name: `labcheck-portal.service`. Last observed active.

Nginx site:

`/etc/nginx/sites-available/labcheck-portal`

Last observed config:

```nginx
server {
    listen 80 default_server;
    listen [::]:80 default_server;
    server_name _;
    server_tokens off;
    add_header X-Content-Type-Options "nosniff" always;
    add_header X-Frame-Options "DENY" always;
    add_header Referrer-Policy "strict-origin-when-cross-origin" always;
    include /etc/nginx/labcheck-sessions/*.conf;
    location / {
        proxy_pass http://127.0.0.1:8000;
        proxy_http_version 1.1;
        proxy_set_header Host $host;
        proxy_set_header X-Real-IP $remote_addr;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
        proxy_set_header X-Forwarded-Proto $scheme;
    }
}
```

Dynamic session include directory exists and was empty at last check:

`/etc/nginx/labcheck-sessions/`

Nginx site is enabled; default site was removed. `nginx -t` succeeded and Nginx was active.

The homepage was verified in Chrome over an SSH tunnel. Screenshot showed the LabCheck heading, intro, 12/21/112 statistics, workspace panel, and “Student access coming soon” disabled state. The “Check server” control reported “Portal online.”

A prior `curl -I http://127.0.0.1/` returned HTTP 405 because it sends HEAD while the FastAPI homepage only accepts GET. This is not a site failure. Use `curl -sS http://127.0.0.1/` for a GET check. Consider adding a proper HEAD handler only if useful.

## 2.6 Current access and exposure

- Portal has only been accessed through SSH local port forwarding.
- No confirmed public DNS/domain deployment.
- No confirmed Cloudflare Tunnel deployment.
- No confirmed TLS configuration.
- No student authentication or invite management exists yet.
- “Start practicing” is intentionally disabled.
- No student session API is implemented yet.
- No gVisor/runsc installation or execution test is confirmed.

Do not expose port 80, 7683, or 7684 publicly without completing the security gates.

## 2.7 Last known service checks

The latest reported service check returned `active` for:

- `labcheck-portal`
- `nginx`
- `docker`

Reconfirm with:

```bash
sudo systemctl is-active labcheck-portal nginx docker
sudo docker ps
sudo ss -ltnp
```

## 2.8 Antigravity Reconciliation Addendum (2026-12-12T15:59Z)

Verified directly on `labcheck-server` (non-sudo checks; see [2026-12-12_baseline_reconciliation.md](../docs/reports/2026-12-12_baseline_reconciliation.md)):

- **VM specs:** Ubuntu `26.04.1 LTS`, Kernel `7.0.0-48-generic` (`x86-64`), `6` vCPUs, `7.2 GiB` RAM + `4.0 GiB` swap, `28 GiB` `/` (`18 GiB` avail) on `60 GiB` disk (`sda`). IP `172.21.106.222` (Docker bridge `172.17.0.1`).
- **Git & repo:** Branched `feat/web-platform` from `main` (`4647dc5`); preserved untracked `.dockerignore`, `Dockerfile`, and `labcheck_antigravity_handoff/`.
- **C11 baseline:** `make headers-check`, `make all`, `make verify-challenges`, `make test` (**53/53** across 9 suites), and `./build/verify_challenges` (**21/21** bundles, **112/112** tests) all passed.
- **Discrepancy — sessionctl & sudoers exist on disk:** `/usr/local/sbin/labcheck-sessionctl` (`-rwxr-x--- root:root`, 3420 bytes) and `/etc/sudoers.d/labcheck-web-sessionctl` (`-r--r----- root:root`, 72 bytes) were found on disk (timestamp `Dec 12 15:33`). Contents could not be inspected because `labadmin` has `SUDO_NOPASSWD=no`. Owner audit recommended.
- **Access limits:** `labadmin` is not in `docker` group and cannot read `/opt/labcheck-portal` (`0750 labcheck-web:labcheck-web`) or `/var/run/docker.sock`.
- **Runtime tools:** `python3` (`3.14.4` / `sqlite3` `3.46.1`), `nginx` (`1.28.3`), `ttyd` (`1.7.7`), `docker-ce` (`5:29.10.2`) installed; `node`/`npm` and `runsc` (`gvisor`) are not installed; `/etc/docker/daemon.json` absent.
- **Live portal:** `curl -sS http://127.0.0.1/api/health` returned HTTP 200 JSON (`12` experiments, `21` challenges, `112` cases); `labcheck-portal`, `nginx`, `docker` all `active`.
