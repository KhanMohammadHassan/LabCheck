# Gate C Review Request — M13 Sandbox & `labcheck-execd` Design

**Date:** 2026-12-12  
**Design Doc:** `docs/M13_SANDBOX_DESIGN.md`  
**Reviewers:** ChatGPT & Gemini Technical LLM

Please review `docs/M13_SANDBOX_DESIGN.md` for:
1. Completeness of the Stage 1 / Stage 2 trust boundary and `labcheck-execd` Unix-socket schema.
2. Hyper-V `gVisor/runsc` (`--platform=systrap`) verification criteria and hostile-code test matrix.
3. Safe retirement of `/etc/sudoers.d/labcheck-web-sessionctl` and `/usr/local/sbin/labcheck-sessionctl`.
