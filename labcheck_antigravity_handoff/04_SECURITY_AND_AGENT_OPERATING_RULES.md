# 4. Security and Agent Operating Rules

## 4.1 Critical threat model

Students submit arbitrary C source code. Compiled programs are untrusted workloads. They may intentionally or accidentally:

- Run forever or consume CPU.
- Allocate large amounts of memory.
- Create many processes or threads.
- Produce excessive output or fill storage.
- Attempt to access files outside their workspace.
- Attempt network access or scan internal services.
- Send signals to other processes.
- Exploit compiler, runtime, kernel, container, or service vulnerabilities.
- Attempt to access another student's work or the host's credentials.

The platform must assume a student may deliberately try to escape the intended restrictions. “Only a few invited students” does not remove this threat.

## 4.2 Current Docker configuration is not sufficient for public hostile-code execution

Current Docker controls include non-root container user, no network, read-only root filesystem, dropped capabilities, no-new-privileges, resource limits, and tmpfs work areas. These are valuable layers, but ordinary Docker containers share the host kernel. Do not describe them as a strong sandbox or claim they prevent container escapes.

The team must test a stronger isolation runtime such as gVisor/runsc or another appropriate sandbox in the actual Hyper-V VM. Verify compatibility and understand limitations before choosing. A runtime name alone is not proof of security; test the actual threat scenarios.

The student execution plane must be isolated from the web/control plane. Compilers and student binaries must not share privileged credentials or broad host mounts with the portal.

## 4.3 Secrets and credentials

- Never write the VM password, SSH private key, API token, cookie secret, database password, or Cloudflare token into this handoff, repository, source code, screenshots, logs, or shell commands that persist in shell history.
- The VM password was disclosed in a chat message and is intentionally omitted. The owner should change it.
- Use Antigravity's secure credential handling, OS credential store, or SSH agent. Prefer a dedicated SSH key with a passphrase rather than embedding passwords.
- Use distinct service credentials, rotate them, and grant least privilege.
- Store app secrets in root-owned environment/credential files with restrictive permissions or an appropriate secret store. Never expose them to frontend bundles.
- Do not copy production secrets to test environments.

## 4.4 Privilege separation

- `labcheck-web` is an unprivileged service account and must remain outside the `docker` group.
- Never mount `/var/run/docker.sock` into the web application.
- Never give FastAPI unrestricted Docker or root shell access.
- Avoid a broad sudoers wildcard that effectively gives a web process a general root command interface. A previous chat draft proposed `NOPASSWD: /usr/local/sbin/labcheck-sessionctl *`; it was not confirmed installed and must not be blindly reused.
- Prefer a narrow, root-owned session broker with a validated API over a Unix socket or an extremely constrained helper. Validate the action, student ownership, session ID, port allocation, quotas, and allowed state transitions on the privileged side.
- Only fixed, reviewed systemd unit templates and fixed container arguments may be invoked. No user-provided shell fragments, image names, mount paths, environment filenames, ports, commands, or arbitrary systemctl arguments.
- Use root-owned directories for systemd environment files and Nginx snippets. Sanitize IDs and use safe file-creation methods. Do not let the web account modify executable scripts, service files, sudoers, or Nginx configuration.
- Ensure cleanup is idempotent and cannot stop a different student's session.

## 4.5 Session and student data isolation

- Each student identity and each execution session must be bound server-side.
- Do not rely on a session ID or URL path as authentication. Random identifiers are not a substitute for access control.
- Enforce ownership checks on every read/write/stop/reconnect operation.
- Use independent workspaces and permissions for students.
- Persist source and progress deliberately. The current tmpfs `user_data` is ephemeral; it is not an acceptable long-term record store.
- Prevent path traversal, symlink attacks, unsafe archive extraction, and untrusted filename use.
- Clean temporary data after the retention period, but preserve durable submissions according to a documented policy.
- Add limits to request size, source size, number of submissions, output size, and retained artifacts.

## 4.6 Network and public exposure

- Keep FastAPI on loopback behind Nginx unless a reviewed topology requires otherwise.
- Keep ttyd bound to loopback. Do not expose ttyd ports directly to the Internet.
- Do not expose SSH, Docker daemon, internal API ports, database ports, or admin/debug endpoints publicly.
- Use HTTPS, secure cookies, CSRF protections where applicable, sane CORS policy, trusted proxy configuration, security headers, rate limits, and request-size/time limits.
- Validate WebSocket proxying and authorization. WebSocket paths must not bypass login/session ownership checks.
- A Cloudflare Tunnel can provide ingress without router port forwarding, but it does not replace application authentication, isolation, or rate limits.
- Never enable public ingress during development just to test a UI.

## 4.7 Data, backups, and change safety

Before migrations, data moves, deletion, image pruning, or infrastructure replacement:

1. Inspect what will be affected.
2. Make and verify a recoverable backup.
3. Test the operation on a copy when practical.
4. Document rollback.
5. Verify the result.

Do not run broad destructive commands such as recursive deletes, Docker volume pruning, database resets, or `git clean -fdx` without understanding the exact impact and obtaining owner approval for irreversible changes.

Do not overwrite the original challenge inventory or professor source materials. Use version control and preserve provenance.

## 4.8 Agent autonomy and approval boundaries

The owner wants Antigravity to act as the primary implementer and not stop for approval on every routine operation. Work autonomously for:

- Reading and mapping the repository.
- Creating branches and implementation plans.
- Editing project files.
- Installing ordinary development dependencies when safe and necessary.
- Building and running tests.
- Creating local prototypes and test containers.
- Producing documentation and screenshots.
- Diagnosing errors and iterating.

Obtain explicit owner approval before:

- Making the service publicly reachable or changing DNS/Cloudflare ingress.
- Disabling security controls or weakening isolation.
- Changing SSH authentication, firewall policy, account privileges, sudoers, or host-wide security settings in a way that could lock the owner out.
- Deleting or overwriting important data, databases, challenge inventories, backups, or user submissions.
- Spending money, subscribing to services, or changing billing.
- Publishing student information or source code.

Do not interpret “no approval for every task” as permission to bypass credential prompts, conceal actions, or make irreversible changes without a recoverable plan.

## 4.9 Technical LLM and ChatGPT review loop

For major architecture or security changes:

1. Antigravity writes a concise proposal and lists assumptions.
2. Technical LLM independently reviews it for correctness, attack surface, and missing cases.
3. Antigravity resolves review comments or records reasoned disagreements.
4. Implementation is completed with tests.
5. Reviewer receives exact diffs, test output, and deployment state; avoid vague “done” claims.

For bug reports, include exact command, full relevant output, expected behavior, actual behavior, environment, and smallest reproducible case. Do not paste credentials into reviewer prompts.

## 4.10 Definition of done

A milestone is complete only when:

- Code is implemented, reviewed, and committed/checkpointed.
- Automated tests pass.
- Relevant manual tests are performed in the real VM/browser.
- Security and data effects are checked.
- Documentation is updated.
- Known limitations are explicit.
- The owner is given a concise report of what changed, how it was tested, and what remains.
