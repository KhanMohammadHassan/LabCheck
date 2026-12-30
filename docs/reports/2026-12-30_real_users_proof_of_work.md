# LabCheck — Real Users: Proof of Work Report

**Date:** 2026-12-30 · **Service:** LabCheck C11 practical platform (public pilot)
**URL:** https://labcheck-server.tail49f31e.ts.net · **Live since:** 2026-12-13
**Source:** production database snapshot (read-only query, 2026-12-30 ~15:20 UTC)
+ live admin-console screenshot below.

## Headline numbers

| Metric | Count |
|---|---|
| External student registrations via the public URL (Dec 13–15, 2026) | **10 students** |
| External students who saved coding drafts | 7 of 10 |
| Drafts saved by external students | 8 |
| Graded submissions by external students | 6 |
| Total accounts in system (incl. admin + test) | 19 |
| Total graded attempts incl. internal testing | 23 (11 ACCEPTED — all internal test accounts) |

LabCheck went live to a small invited pilot on 2026-12-13. Within the first
three days, **10 external students registered themselves through the public
URL** and used the platform — browsing challenges, writing C code in the
browser workspace, and submitting for sandbox grading. Registration was
opened to everyone (no invitation code) on 2026-12-30, removing the last
barrier to joining.

## Real external students (from production DB)

| Username | Display name | Cohort | Joined (UTC) | Drafts | Submits | Accepted | Last submit (UTC) |
|---|---|---|---|---|---|---|---|
| zohaa | Zoha Mir | zoha | 2026-12-13 | 1 | 0 | 0 | — |
| gagan.gowda_18 | Gagan Gowda | gagan | 2026-12-13 | 0 | 0 | 0 | — |
| rainy | Parjanya | parjanya | 2026-12-13 | 1 | 1 | 0 | 2026-12-13 12:04 |
| rizwan | Shaikh Rizwan | FE | 2026-12-14 | 0 | 0 | 0 | — |
| spidervwrse.ink | ARYA NITIN SATAVASE | ARYA | 2026-12-14 | 0 | 0 | 0 | — |
| gagan.gowda_20 | Gagan | gagan | 2026-12-14 | 2 | 3 | 0 | 2026-12-14 15:45 |
| aure | Aurelius | Aurelius | 2026-12-14 | 1 | 0 | 0 | — |
| rishi | rishiwanth | free 5 | 2026-12-14 | 1 | 0 | 0 | — |
| m_k_c_p | Michelle | michelle | 2026-12-14 | 1 | 1 | 0 | 2026-12-14 17:35 |
| hitakshi_08 | Hitakshi Roy | hitsakshi | 2026-12-15 | 1 | 1 | 0 | 2026-12-15 18:33 |

**Honest status:** the 6 external submissions were graded FAILED (incorrect
solutions — students are learning/practising; none had an ACCEPTED solution
yet at snapshot time). The ACCEPTED results in the system (11) belong to
internal test accounts listed below. This report claims registrations and
usage, not completions.

## Account accounting (19 total, for transparency)

- **External students: 10** (table above)
- **Owner demo account: 1** — `hassan` (Khan Mohammad Hassan Riyaz, joined 2026-12-13; 1 draft)
- **Admin: 1** — `admin`
- **Test/internal: 7** — `staging_student`, `e2e_mxlmng2r`, `e2e_mxlo52lj`,
  `e2e_mxlo6n72`, `checkup1214`, `openreg1230`, `browserreg1230`
  (created by automated verification; excluded from all "real user" counts)

## Evidence screenshot

Live Instructor/Admin Console (2026-12-30) showing the Users table —
all accounts above are visible rows (external students are the
personal-name/cohort rows; FE-STAGING/FE-E2E rows and the Dec-30 test rows
are the internal accounts listed in the accounting note):

![Admin dashboard users](2026-12-30_admin_dashboard_users.png)

## Platform facts at snapshot

- Public URL live since 2026-12-13; code execution enabled for the pilot
- 21 challenges / 112 grading tests available (health endpoint)
- Zero-ongoing-cost hosting ($0: home Hyper-V VM + Tailscale Funnel;
  Cloudflare Access/domain route is the planned durable upgrade)
- Invite-only at pilot launch (Dec 13–29); **open registration since
  2026-12-30** — anyone can now create an account and start practising
