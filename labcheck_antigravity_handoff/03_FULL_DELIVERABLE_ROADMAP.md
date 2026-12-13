# 3. Full Deliverable Roadmap and Acceptance Criteria

This roadmap replaces the previous “rush a small beta” framing. The owner has explicitly changed the goal: prioritize a complete, reliable, easy-to-use student deliverable. A limited invite-only deployment may be used later as a controlled release stage, but it is not the definition of completion.

## 3.1 Delivery principles

1. Preserve the proven C engine and academic inventory.
2. Build for students with minimal Linux/terminal experience.
3. Prefer a cohesive end-to-end product over a collection of demo components.
4. Keep production security and durability in the design from the beginning.
5. Maintain the CLI as a reference/fallback until the new product is proven.
6. Build, test, document, deploy, and verify the entire workflow.
7. Do not open public access before all release gates pass.

## 3.2 Workstreams / milestone plan

The earlier progress labels M0–M10 represented infrastructure, repository validation, containerization, terminal proof of concept, and portal setup. The original detailed M0–M10 definitions were not fully preserved in this handoff. Reconstruct the precise historical milestone mapping from project notes or repository documents if needed, but do not spend time rewriting completed work.

### M11 — Product architecture and web application

**Status:** Partially complete. Basic homepage and health API exist; no full student workflow exists.

Tasks:

- Inspect current repository and portal.
- Produce an ADR deciding whether the primary student UX is browser-native or browser terminal based. Consider the existing ncurses/Vim interface's usability limitations.
- Define frontend/backend contracts and domain model.
- Build polished student-facing pages: welcome/login, dashboard, experiment list, experiment details, coding workspace, run/submit results, progress, help.
- Build instructor/admin pages for managing access and reviewing health/progress.
- Add consistent design system, responsive layout, accessibility, and meaningful loading/error states.
- Keep frontend and backend code organized, typed where practical, and maintainable.

Acceptance:

- A new student can understand the landing page and dashboard without instructions from the developer.
- Core student workflow can be completed from a browser with no local software installation.
- UI has no dead buttons or placeholder actions.
- All pages work at normal laptop sizes and degrade gracefully on smaller screens.
- Existing C CLI still builds and passes regression tests.

### M12 — Identity, roles, persistence, and administration

Tasks:

- Student accounts and invite/registration process.
- Instructor/admin role with explicit authorization checks on every administrative endpoint.
- Secure session/cookie management and logout/revocation.
- Rate limiting and login abuse protection.
- Password reset or a safe institutional sign-in strategy; decide based on actual hosting constraints.
- Database schema and migrations for users, roles, experiments, attempts, submissions, evaluation results, and audit events.
- Durable storage for source code and progress across browser disconnects, session restarts, and deployments.
- Per-student ownership boundaries; one student must never read or overwrite another student's files/results.
- Data retention/export/backup strategy.

Acceptance:

- Students cannot access another student's account, submissions, or sessions.
- Admin privileges are not granted by trusting frontend state.
- Data survives sign-out, server restart, and session expiration.
- Database migrations and backup/restore are tested.

### M13 — Execution architecture and sandboxing

Tasks:

- Define a threat model for arbitrary student-submitted C code.
- Evaluate gVisor/runsc and suitable alternatives in the actual Hyper-V Ubuntu VM.
- Verify compatibility with the required compiler, ncurses if retained, editor/runtime, and TTY behavior if applicable.
- Run hostile-code test cases in a disposable test environment: fork bomb, infinite loop, memory exhaustion, filesystem writes, network access, process signalling, attempts to inspect host/container data, and timeout behavior.
- Apply per-run CPU, memory, process, file-size, disk, and wall-clock limits.
- Restrict network egress; default student programs should have no network access unless explicitly needed.
- Ensure students cannot access Docker socket, host files, host credentials, other users' workspaces, or service control interfaces.
- Separate control plane (web/API/session manager) from untrusted execution plane.
- Avoid shared writable filesystems between students.
- Define container/image patching and rebuild process.

Acceptance:

- Sandbox tests demonstrate enforced limits and isolation in the actual VM.
- One student's process cannot disrupt or inspect another session.
- Student code cannot control Docker or the host service manager.
- Execution service exposes a narrow API and never accepts arbitrary host commands or paths.
- Security findings are documented and resolved or explicitly accepted by the owner before release.

### M14 — Complete integration, operations, reliability, and quality

Tasks:

- Integrate authentication, browser workspace, compilation, evaluation, persistence, and progress into one coherent workflow.
- Automatic cleanup of expired, abandoned, and failed sessions.
- Recovery for browser refresh, network drop, VM restart, or backend restart.
- Concurrency limits and queue behavior based on measured VM capacity, not assumptions.
- Observability: structured logs, health checks, metrics for active sessions, failures, CPU/RAM/disk use, and audit events.
- Admin emergency controls: disable new sessions, revoke users, terminate a session, and stop the execution service.
- Backup and restore test.
- Accessibility and browser compatibility testing.
- Automated end-to-end test suite for main student journey.
- Load test at the intended maximum student concurrency; record resource usage and failure modes.
- Document known limits and support procedure.

Acceptance:

- Full student workflow passes end-to-end tests.
- Disconnect and expiry cleanup work without leaking sessions or data.
- Admin can disable execution immediately.
- Measured capacity is documented and concurrency is configured below safe limits.
- Logs contain enough detail to debug without leaking secrets or student source unnecessarily.

### M15 — Deployment and release

Tasks:

- Decide on domain and hosting/network topology.
- Use HTTPS everywhere; configure secure cookies and trusted proxy settings.
- Configure Cloudflare Tunnel or another reviewed ingress path. Do not expose Docker, ttyd, internal API, or management ports directly.
- Set DNS, TLS, access policy, rate limits, and request size/time limits.
- Configure systemd services with least privilege and restart policies.
- Create deployment/rollback scripts and documented release procedure.
- Configure backups, monitoring, alerting, updates, and incident response.
- Run a private invite-only acceptance cohort before wider launch.
- Publish a student quick-start guide and instructor/admin guide.

Acceptance:

- Public URL serves the site over HTTPS.
- No internal management port is reachable from the Internet.
- Fresh install/recovery can be reproduced from documentation.
- Rollback and data restore procedures are verified.
- Owner signs off on student usability, security, and release scope.

## 3.3 Required end-to-end product acceptance test

A test student must be able to:

1. Access the published website.
2. Create or activate an authorized account.
3. Sign in and see their dashboard.
4. Open a specific experiment and read its exact official problem statement.
5. Start a coding workspace without knowing VM, Docker, SSH, or Linux commands.
6. Write and save a C solution.
7. Compile and run it with useful diagnostics.
8. Submit it and receive deterministic evaluation feedback.
9. Leave and return later with their source and progress intact.
10. Sign out and be unable to access the account without authenticating again.

An instructor/admin must be able to:

- Invite, disable, and revoke student access.
- View student/session status and system health.
- Terminate a misbehaving or abandoned session.
- Disable new code execution immediately.
- Review errors and audit records without exposing unrelated student data.

## 3.4 Build and regression gates

At minimum, run the existing project gates after relevant changes:

```bash
cd /home/labadmin/LabCheck
make clean
make headers-check
make all
make verify-challenges
make test
./build/verify_challenges
```

Expected baseline from the last successful run: 53/53 unit tests, 21/21 challenge bundles, and 112/112 evaluation cases. Confirm exact current target names in the Makefile before executing. Do not delete user data with `make clean`; check its implementation first.

Add automated tests for every new API, authorization rule, session lifecycle, persistence boundary, and frontend workflow. Keep a test matrix and provide real command output as evidence.

## 3.5 Release staging

A controlled invite-only pilot is useful for validating usability and capacity after the core security and persistence requirements pass. It is a release stage, not an excuse to defer the execution security model or student data integrity. A handful of users can still submit hostile programs or access another student's data if the architecture is flawed.
