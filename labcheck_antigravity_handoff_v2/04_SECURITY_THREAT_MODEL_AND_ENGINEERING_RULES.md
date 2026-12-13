# 4. Security Threat Model and Engineering Rules

## 4.1 Threat model

Student source compiles to arbitrary native code. Treat every submitted program, compiler diagnostic, stdout/stderr byte, uploaded source file, custom input, and generated artifact as untrusted. Risks include CPU/memory/PID/disk exhaustion, output flood, filesystem escapes, symlink/FIFO attacks, network scanning, process signalling, kernel/runtime exploits, hidden-test/reference disclosure, cross-user access, XSS, CSRF, credential stuffing, and abuse of privileged control interfaces.

## 4.2 Trust boundaries

1. Browser/student input: untrusted.
2. FastAPI control plane: trusted application code, but not privileged to manage Docker or host services directly.
3. `labcheck-execd`: narrow privileged broker with strict schema and allowlists.
4. Stage 1 sandbox: untrusted compiler/student workload; contains only needed compiler/toolchain, solution source, and current stdin/test input stream. Never mount reference implementation or hidden expected outputs.
5. Stage 2 grader: trusted comparison only; it consumes bounded output bytes and expected files, does not execute student code.
6. Host and persistent DB: protected; no direct student or sandbox write path beyond bounded broker-mediated outputs and app-controlled storage.

## 4.3 Two-stage execution requirements

- Run/Submit requests are validated for body, source, input and challenge ID.
- Stage 1 compiles once per submission when technically correct and safe, then executes each test. Each test receives a fresh working directory. Compiled binary/source and required input are read-only/non-writable to student process. Confirm process-group cleanup between tests and destroy the ephemeral sandbox after the batch.
- Prefer sending hidden test input through stdin/pipe rather than making hidden `.in` files browseable inside student filesystem.
- Stage 1 returns bounded raw stdout/stderr and artifact bytes or Base64. Preserve NUL bytes and invalid UTF-8. JSON text alone must not truncate arbitrary binary data.
- Stage 2 uses exact existing `exact`, `norm_ws`, `float_tol` comparator behavior and declared-file comparison. Verify APIs and refactor only with parity tests; do not assume a helper function exists until source inspection proves it.
- For `EXP12-Q01` `encrypted.txt`, safely inspect/capture only a regular file. Use `lstat()`/`O_NOFOLLOW`, safe open flags, `fstat()`, and require `S_ISREG`; bound file size. Reject symlinks, FIFOs, sockets, devices, and directories. Compare bytes exactly, including no trailing newline where required.
- Never expose hidden test input/output/files or `reference.c` via student APIs, frontend bundles, logs or diagnostics.

## 4.4 Runtime isolation

- Test gVisor/runsc on the real Hyper-V VM; `systrap` is the proposed starting platform. Do not assume `/dev/kvm` or nested virtualization.
- Verify resource-limit behavior (`RLIMIT_FSIZE`, `RLIMIT_AS`, `RLIMIT_CPU`), process-group kill/reaping, filesystem/network isolation and compiler latency.
- Apply `--network none`, read-only rootfs, no capabilities, no-new-privileges, PID/memory/CPU/file size/output/time limits, unprivileged UID, bounded tmpfs, and ephemeral cleanup as appropriate to chosen runtime.
- Test AppArmor/seccomp/user namespaces. A fallback to hardened `runc` must not be treated as equal to gVisor without an explicit residual-risk review and owner decision.
- Do not enable public execution if any critical hostile-code isolation test is unverified or failing.

## 4.5 Privilege boundary

- `labcheck-web` must not be a member of Docker group and must not read/write `/var/run/docker.sock`.
- Do not install or use a wildcard sudoers rule such as `labcheck-sessionctl *` for web-triggered privileged actions.
- Preferred interface is `labcheck-execd` over Unix socket, socket owner/group/mode controlled by systemd/tmpfiles. Broker validates a small JSON schema and allowlisted challenge IDs/modes; no arbitrary host paths, commands, shell fragments, container names, or Docker parameters.
- Generate job IDs and paths inside trusted code, never trust caller-supplied host paths.
- Keep control plane and execution plane separate.

## 4.6 Authentication and application security

- Invite-gated account creation by default.
- Argon2id password hashes (or reviewed modern equivalent); never store plaintext.
- Generic login errors and IP/account rate limits.
- Server-side role checks on all admin routes.
- Opaque server-stored sessions; hash tokens at rest; HttpOnly, SameSite=Lax, configurable Secure flag false only for local HTTP-over-SSH tests and true on HTTPS; CSRF token/protection for state-changing routes.
- No secrets in code, config committed to Git, Markdown, chat prompts, browser automation logs or screenshots.
- Escape user-controlled content. Render diagnostics, stdout, stderr and artifact previews with `textContent` or safe auto-escaped template contexts. Never place untrusted data in `innerHTML`.
- Request/body/source/custom-input limits. Nginx request body maximum 256 KiB as broad upper bound; API enforces tighter field limits.
- Atomic attempt numbering: DB `UNIQUE(user_id, challenge_id, attempt_no)` and allocate under `BEGIN IMMEDIATE` with per-user active-job lock.

## 4.7 Database and persistence

- SQLite WAL initially; `foreign_keys=ON`, `synchronous=NORMAL`, `busy_timeout=5000`; one Uvicorn worker unless architecture changes and DB concurrency is revisited.
- Durable DB-backed drafts and immutable official submission snapshots; do not depend on tmpfs `user_data` as permanent storage.
- Online backup with SQLite backup API; prove restore from backup.
- Strict per-user ownership checks. Never trust a user ID passed by the browser if it can be derived from the authenticated session.

## 4.8 Network and release

- FastAPI binds `127.0.0.1:8000` behind Nginx.
- No public Docker, broker socket, DB, ttyd, SSH or internal API ports.
- HTTPS only for public release. Cloudflare Tunnel does not replace auth, app-level rate limits or sandboxing.
- Public access / DNS / tunnel / firewall / TLS production changes require an explicit owner release decision.

## 4.9 Agent operations and data safety

Antigravity may autonomously inspect, edit, build, test, install ordinary dev dependencies, create local branches/checkpoints, and update docs. Before destructive DB migrations, deleting user data/backups, changing SSH/firewall/account privileges, relaxing host security, spending money, or exposing a public service, prepare a safe plan and preserve rollback; public release still requires owner sign-off.

Before any database or host change: inspect, back up, verify the backup, document rollback, then apply. Never use broad destructive cleanup without understanding consequences.
