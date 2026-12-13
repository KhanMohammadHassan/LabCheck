# Product Traceability Matrix (PRODUCT_SPEC v0.1 → implementation → evidence)

**Date:** 2026-12-13 · **Status legend:** ✅ covered by automated test ·
🟡 partial/manual evidence · ❌ gap (tracked to milestone)

## §2.1 Sign-in & invitation
| Criterion | Implementation | Evidence | Status |
|---|---|---|---|
| Invite-gated registration, expiry/max-uses/revoke | `portal/app/main.py` register + admin invites; `invites` table | slice: single-use exhaustion; M14-C: batch max_uses=2, expired, revoked rejected | ✅ |
| Argon2id hashing, ≥10 chars | `auth.hash_password` (argon2-cffi), register schema | slice + M14-C registrations | ✅ |
| Generic errors, rate limits (IP + account) | `SlidingRateLimiter` login_ip 15/min, login_id 10/min, register 10/min, exec 12/min | M14-C: 429s observed both loops, no 5xx | ✅ |
| HttpOnly/SameSite=Lax/Secure-configurable opaque sessions, hashed at rest | `auth.set_session_cookie`, `hash_token` in `sessions` | slice logout→401; cookie flags by code audit | ✅ |
| CSRF on all state-changing routes | `verify_csrf` (hmac compare) | slice draft; M14-C run/submit 403 without token | ✅ |

## §2.2 Dashboard & progress
| Live solved/experiments/marks/recent; ordered experiments with status pills; resume CTA; filter/search | `dashboard.html` + `GET /api/challenges` progress fields | Playwright journey (dashboard render, challenge links); API all-21 test | 🟡 (filter/search UI present, not separately exercised in journey) |
| Practice marks labeled distinct from college marks | help page line + dashboard labels | code/template audit (`help.html:14`) | 🟡 |

## §2.3 Navigation
| Breadcrumb, save-state, challenge switcher; flush autosave on navigate; 404 clean | workspace header + `#save-status`; autosave debounce 1.2 s | Playwright (save/restore); invalid-id API behavior via slice patterns | 🟡 (no in-workspace challenge *switcher dropdown* — navigation goes via Dashboard; accepted UX deviation, revisit in polish) |

## §2.4 Problem & I/O pane
| Official question / I/O contract / samples / provenance separated; EXP12 file notice; never expose reference/hidden tests | `workspace.html` sections; `challenges.load_public_challenges` (reads only problem/meta/samples/source_note) | Playwright screenshot (all sections); M14-A leak checks (keys + hidden-output content) | ✅ |

## §2.5 Editor & autosave
| Starter template, highlighting, line numbers, Tab→spaces, Reset confirm, Download .c | CodeMirror 6 single-bundle (fixed M14-C), `workspace.js` reset/download | Playwright journey (type/paste, Saved vN, reload restore); slice conflict 409 | ✅ |
| Two-tier autosave (localStorage instant + server debounce), draft version conflicts | `workspace.js` localKey + PUT draft `expected_version` | slice 409 test; Playwright reload restore | ✅ |

## §2.6 Run & Submit
| Run (sample/custom stdin, exact GCC profile, limits, diagnostics, EXP12 preview, no attempt recorded) | `POST /run` → worker `sandbox-run` | slice run compile-error case; M14-B EXP12 preview bytes; differential binary/overflow fixtures | ✅ |
| Submit (immutable snapshot, compile-once, all tests, marks, infra≠attempt) | `POST /submit` → two-stage worker; attempt insert only after successful grading | differential suite; Gate B2 atomic numbering; sentry-death hostile case | ✅ |
| Kill-switch → 503 while reading/editing still works | DB `execution_enabled` + handlers | slice + M14-C restart persistence | ✅ |

## §2.7 Feedback & history
| Compile hints + raw diagnostics; per-test cards without hidden data; attempt history view/load | `hints.py`, submit response tests[], `GET attempts` + `GET /api/attempts/{id}` + JS Load Code | slice hints/cross-user 403; Playwright submit ACCEPTED + history #1 (Load Code button present, not auto-clicked) | 🟡 |

## §2.8 Recovery & sign-out
| Draft/progress survive refresh, restart, sign-out; job-status recovery endpoint | server drafts + DB attempts; logout revokes session row | Playwright reload-restore + logout→login redirect; slice restart checks | 🟡 (no `GET /api/jobs/{id}` — submits are synchronous; recovery path is attempts-list refetch. Documented deviation, revisit only if submit latency grows) |

## §2.9 Admin / instructor
| Server-side role checks; invites; disable/revoke; kill-switch; health; progress; audit log | `/api/admin/*` + `log_audit` | M14-C suite (403 matrix, disable revokes sessions+login 403, kill-switch across restart, batch/expired/revoked invites) | 🟡 (no CSV/JSON export endpoint yet — M15 scope; admin *page* UI not browser-exercised this milestone) |
| Password reset via one-time token | — | — | ❌ (no reset flow; institutional sign-in strategy still an open owner decision from PRODUCT_SPEC §5) |

## §2.10 Security, retention, help
| Caps (64 KiB source/stdin, 256 KiB body Nginx+app, per-user exec limits, semaphore 3) | execd + portal validation | hostile matrix + Gate B2 + schema fuzz | ✅ |
| Hostile-code sandbox verification (full matrix) | runsc systrap two-stage | 44-check hostile suite ALL PASS (Gate D2 + B2 + M14-B/C additions) | ✅ |
| Backups (online snapshot + tested restore) | `cli backup-db` / `backup_db` (SQLite backup API) | slice backup-exists check; **restore drill is M14-D** | 🟡 |
| Help page (C11 pitfalls, comparators, EXP12, marks distinction) | `/help` template | template audit + live curl 200 | 🟡 (content present; beginner comprehension is the M14-C usability spot-check, formal acceptance in M15 pilot) |
| F1 compiler-descendant proof | `execd/tests/probes_gcc_status.sh` | M14-C: driver+cc1+as (+collect2 prior run) all uid 10002, caps 0 | ✅ |
| F2 Stage-2 no-exec (execveat + malicious artifact) | `execd/tests/probe_stage2_noexec.py` | M14-C: 1 execve total both traces; evil ELF artifact graded FAILED as data | ✅ |
| F9 per-job NPROC isolation | hostile concurrent case | M14-C: 3 fork bombs + benign concurrent — benign completes, all contained | ✅ (host UID 10001 shared across containers; isolation is via per-container supervisor/pids/wall — documented policy) |
| XSS-safe rendering | zero `innerHTML` in static/templates (audit), textContent everywhere, Jinja autoescape | M14-C payload test (script literal transported + rendered inert in journey, 0 console errors) | ✅ |

## Open gaps carried forward
1. Password-reset / institutional sign-in flow — owner decision (PRODUCT_SPEC §5), M15 scope.
2. Admin CSV/JSON progress export endpoint — M15 scope.
3. In-workspace challenge switcher dropdown (Dashboard-mediated navigation today) — polish/M15.
4. `GET /api/jobs/{id}` recovery endpoint — synchronous-submit deviation documented above.
5. Admin page + Load-Code button + dashboard filter — browser-verify in M14-D/M15 pilot.
