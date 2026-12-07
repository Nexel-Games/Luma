# Luma Engine — Beta Release Blockers

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

Only **verified or clearly-evidenced** items that block an approved 1.0 Beta. Revision `bee080c4`. Note: this branch is mid-feature; evaluate blockers against `main` for the actual release cut.

## Confirmed blockers (evidence in-hand)

| # | Blocker | Evidence | Why it blocks | Minimum fix |
|---|---|---|---|---|
| B1 | Gameplay-control path undefined for beta scope | F61/F59/F60: no ScriptComponent runtime, Lua unused, XGraph absent | Cannot author gameplay logic; "make a game" workflow incomplete | **Scope decision** + (if in scope) minimal native `ScriptComponent` init/update/event lifecycle |
| B2 | Icon atlas load failure | `IconTests` fails on `SlateIcons.png` | If real, editor chrome (toolbar/outliner icons) is broken for users | Verify live; fix PNG/loader |
| B3 | Beta documentation + example project missing | Only `Foundation.md`; `TestProject/` exists but undocumented | Beta must be "a usable dev environment," not just binaries | Install guide, editor overview, 1 documented example project |

## Evidence-pending (must be verified before the beta cut; currently INSUFFICIENT EVIDENCE, not cleared)

These are **not** proven broken, but the beta checklist requires positive evidence this audit could not produce in a non-interactive session. Each needs a live-editor pass.

| # | Must verify | How |
|---|---|---|
| E1 | Editor launches + repeated startup/shutdown stable | Launch `build/bin/Development/LumaEditor.exe`, open project browser, create/open/save, 10× restart |
| E2 | Play → Stop restores authored scene, no leaks over N cycles | Repeated PIE cycles; compare scene state; watch memory counters (F02 leak report) |
| E3 | Scene save/load round-trip in the editor (not just unit test) | Author scene, save `.lscene`, reopen, diff |
| E4 | Import → Content Browser → drag into viewport → renders | glTF/FBX import end-to-end with live render |
| E5 | Material edit → live preview/viewport update → save/reload | Edit material, confirm live propagation |
| E6 | Animation clip + Animation Blueprint plays on a skeletal mesh | Load skeletal mesh, play clip, run a 2-state machine |
| E7 | Example plugin (RigBuilder/SampleSpinner) loads in the distributed editor | Enable/disable, confirm panel/menu registers, state persists |
| E8 | Distributed editor runs outside the dev tree (deps/shaders/assets present) | Copy `build/bin/Release` + content to a clean path and launch |

## Explicitly NOT beta blockers (scope out for beta)
- Physics (F30), standalone packaging (F66), networking/nav/save/localization/VFX (F69), crash reporting (F67) — classify **Deferred** unless approved scope says otherwise.
- The 5 failing unit tests (CRITICAL_ISSUES P2-1..P2-3) are WIP/stale and do **not** block beta on `main`; fix before merging this branch.

## Recommendation
Beta readiness hinges on **(1)** one scope decision (B1 scripting) and **(2)** completing the E1–E8 live-verification pass. The implemented surface is broad and unit-test-healthy; the gap is *verified interactive behavior* and *productization (docs/example/distribution test)*, not missing core technology.
