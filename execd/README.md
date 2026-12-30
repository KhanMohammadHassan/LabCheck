# labcheck-execd — execution broker (M13)

`labcheck-execd` is the narrow privileged broker from ADR-001 Option B /
`docs/M13_SANDBOX_DESIGN.md`. It is the only component allowed to talk to
Docker. The portal (`labcheck-web`) never gets Docker socket access, Docker
group membership, or sudoers rights.

## Trust boundary

- **Stage 1 (untrusted, inside sandbox):** one ephemeral container per job
  (`docker run --rm --init --runtime=runsc --network none --read-only
  --cap-drop=ALL --security-opt=no-new-privileges --pids-limit=64
  --memory=512m --cpus=1`, tmpfs `/work` + `/tmp`). The container image
  (`labcheck-sandbox:local`, see `Dockerfile.sandbox`) contains only a C11
  toolchain and `labcheck_eval_worker` — no challenge data, no
  `reference.c`, no expected outputs.
- The worker compiles `solution.c` once as container-root, then runs each
  student process dropped to **uid/gid 10001** (`--run-as-uid` in
  `src/process_runner.c`). Test stdin files are staged `0600 root` under a
  `0700` directory and inherited as fd 0, so student code cannot read other
  tests' inputs by path. Each test gets a fresh worker-owned work dir.
- **Stage 2 (trusted):** not in this broker. It returns bounded Base64
  Stage-1 JSON; the portal runs `grade-batch` outside the sandbox.

## Protocol

Unix socket `/run/labcheck-execd/execd.sock` (`0660 root:labcheck-web`),
one request per connection (half-close to end request), one JSON line back.
Request ≤ 256 KiB, strict schema — unknown fields are rejected:

```json
{"mode":"run","challenge_id":"EXP01-Q01","source_code":"…","stdin_text":"…",
 "timeout_ms":1000,"memory_mb":256,"output_limit_bytes":65536,
 "max_open_fds":64,"artifacts":[]}
{"mode":"evaluate","challenge_id":"EXP04-Q02","source_code":"…",
 "timeout_ms":1000,"memory_mb":256,"output_limit_bytes":65536,
 "max_open_fds":64,"artifacts":[]}
```

`challenge_id` must match the on-disk canonical allowlist; limits are
range-checked here regardless of caller. Responses:
`{"ok":true,"job_id":"…","run":{…worker JSON…}}`,
`{"ok":true,"job_id":"…","stage1":{…worker JSON…}}`, or
`{"ok":false,"error":"…"}` with generic messages only.

Global concurrency is capped at 3 jobs (`LABCHECK_MAX_CONCURRENT_EXEC`).

## Deploy / rollback

```bash
sudo bash execd/deploy.sh        # build image, install to /opt/labcheck-execd, enable service
systemctl status labcheck-execd
journalctl -u labcheck-execd -n 50 --no-pager
```

Rollback: `sudo systemctl disable --now labcheck-execd.service`, restore
`/etc/systemd/system/labcheck-execd.service.bak-*` if one was made by the
deploy script, `daemon-reload`. Removing the gVisor runtime is separate:
restore `/etc/docker/daemon.json.bak-runsc-install` (or
`daemon.json.bak-before-runsc`) and restart Docker.

## Tests

- `portal/tests/` — worker parity + portal slice (host, execution modes
  `mock`/`local_dev`).
- `execd/tests/test_execd_hostile.py` — run **as root on the server** with
  the service installed (`sudo python3 execd/tests/test_execd_hostile.py`):
  hostile-program matrix through the real socket (infinite loop, memory
  bomb, fork bomb, output/disk flood, network probe, `/etc/passwd` +
  Docker-socket probe, `kill(-1)`, hidden-input read attempt, symlink
  artifact) plus container/job-dir cleanup checks.
