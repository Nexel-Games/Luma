# Luma Engine 1.0 Beta — Release Readiness Scorecard

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

Revision `bee080c4` · 2026-11-30 · based on the 69 features in `FEATURE_VERIFICATION_MATRIX.md` and the unit-test run (1031 cases, 1026 pass).

## Feature counts (all discovered features)

| Metric | Count |
|---|---|
| Discovered features | 69 |
| COMPLETE | 33 |
| PARTIAL | 23 |
| BROKEN | 3 |
| MISSING | 8 |
| UNVERIFIED (live-only; tracked within COMPLETE/PARTIAL rows) | see note |
| OUT OF SCOPE (declared) | 0 |

> **UNVERIFIED note:** Many COMPLETE/PARTIAL features are backed by passing unit tests + source integration but **not** interactively verified (no live editor run this session). They are counted by their source/test status, with the live gap flagged per row and aggregated as the "evidence-pending" band E1–E8.

## Beta-requirement scorecard

| Metric | Count |
|---|---|
| Required-beta features (Req) | 30 |
| Verified-complete beta features (unit-test + integration evidenced) | 17 |
| Partial beta features | 10 |
| Broken beta features | 2 (icons F52; content-browser thumb F44 — both WIP) |
| Missing beta features | 1 (gameplay scripting F61 — scope-dependent) |
| Unverified beta features (live behavior pending) | most Req rows also need E1–E8 |

### Verified beta completion percentage
`Verified-complete beta requirements / Total approved beta requirements`
= **17 / 30 = ~57%**

**Reported separately (do not add to the above):**
- Partial beta requirements: 10 (~33%) — implemented, need finishing/wiring/live-verify.
- Broken: 2 (~7%) — WIP branch regressions, fixable before merge.
- Missing: 1 (~3%) — gameplay scripting, pending scope decision.

> This percentage is intentionally conservative: it counts only requirements with both passing automated evidence **and** confirmed integration, and does **not** credit the large partial band or interactively-unverified items. With the E1–E8 live pass completed and the scope decision made, the realistic verified figure is expected to rise substantially, because most "partial/unverified" Req items are implemented and unit-test-healthy.

## Optional / experimental / deferred (separate counts)

| Category | Count | Examples |
|---|---|---|
| Optional (ship if ready) | ~22 | clustered/area/sky lighting, post-process, prefabs, animation, rigging, plugins, canvas UI, graph editor, python material gen |
| Experimental | 1 | terrain/landscape (active WIP) |
| Deferred (post-beta) | ~9 | physics, packaging, crash reporting, networking, nav/AI, save-game, localization, VFX, Lua/XGraph |

## Test health
- Unit test cases: 1031 · pass 1026 · fail 5 (all WIP/stale — see CRITICAL_ISSUES)
- Assertions: 57,079 · fail 7
- Test files: 166 · Test LOC: ~27,944
- Pass rate: **99.5% of cases, 99.99% of assertions.**

## Readiness one-liner
Broad, unit-test-healthy implemented surface; **~57% of beta requirements verified-complete** by automated+integration evidence, with most of the remainder implemented-but-interactively-unverified. Gating items: 1 scope decision (scripting) + the E1–E8 live pass + beta docs/example/distribution test.
