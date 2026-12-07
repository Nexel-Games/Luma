# Luma Engine 1.0 Beta — Completion Roadmap

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

Dependency-aware, independently-verifiable milestones to reach beta from `bee080c4`. Ordered by dependency + leverage. Each milestone has acceptance criteria and a verification method. **This is a plan, not authorization to implement.**

## Milestone 0 — Clean the branch (prereq)
- Fix skeletal-mesh thumbnail threading (P2-1); add/gate Landscape expression compile coverage (P2-2); update stale count assertions (P2-3); verify/fix icon atlas (B2).
- **Accept:** `LumaTests` 100% green on `main` after merge. **Verify:** `ctest`/`LumaTests.exe`.

## Milestone 1 — Live-verification pass (highest leverage)
Execute RELEASE_BLOCKERS E1–E8 in the running editor; record PASS/FAIL per item with notes.
- **Accept:** editor startup/shutdown ×10 stable; PIE play→stop restores scene with no leak growth; scene save/load, import→render, material live-edit, animation playback, plugin load, and out-of-tree launch all confirmed.
- **Verify:** manual editor session + memory leak report (Core tracking) + screenshots/logs.
- **Depends on:** M0.

## Milestone 2 — Gameplay path scope decision + minimum implementation
- **Decide:** beta advertises gameplay scripting? 
  - **If no:** document beta as authoring + play-preview; mark Lua/XGraph/C++-gameplay Deferred. (Zero code.)
  - **If yes:** minimal native `ScriptComponent` with init/update/event lifecycle, attachable in Inspector, ticked by the PIE runner; one example script driving an entity with input.
- **Accept:** either a written scope note, or an example scene where a script moves an entity in Play mode.
- **Verify:** PIE session. **Depends on:** M1 (play mode), Scene/Jobs.

## Milestone 3 — Camera & viewport correctness
- Wire PIE to primary `CameraComponent` (edit uses editor camera); add rotate/scale gizmos + axis constraints + snapping; viewport view modes.
- **Accept:** play uses game camera; move/rotate/scale with snapping works.
- **Verify:** editor session. **Depends on:** M1.

## Milestone 4 — Asset/editor polish for daily use
- Content Browser async thumbnails for all types; Inspector add/remove-component UI; Outliner context menu (rename/duplicate/delete/parent); Console filtering + clickable errors.
- **Accept:** full scene authoring from the UI without workarounds.
- **Verify:** editor session + existing panel tests extended. **Depends on:** M0.

## Milestone 5 — Stability & distribution
- Repeated open/close, save/load, import-failure, invalid-graph, plugin-failure handling; crash log path; one clean out-of-tree distribution of `Release` (deps/shaders/assets).
- **Accept:** no deterministic crash/data-loss in core workflows; distributed editor launches and creates a project.
- **Verify:** scripted stress loops + clean-machine (or clean-folder) launch. **Depends on:** M1.

## Milestone 6 — Beta documentation + example project
- Install/system-requirements, editor overview, scene/import/material/animation guides, known limitations, 1 documented example project; reconcile `GOAL.md` status with this audit.
- **Accept:** a new user can install, open the example, and author a scene from the docs.
- **Verify:** doc walkthrough by someone unfamiliar. **Depends on:** scope frozen (M2).

## Milestone 7 — Beta candidate sign-off
- Re-run full suite; re-walk E1–E8; freeze scope; tag `v1.0-beta`.
- **Accept:** scorecard verified-beta-completion at target; RELEASE_BLOCKERS empty; CRITICAL_ISSUES has no open P0/P1.

## Parallelism
M0 and M6 (docs) can start immediately and in parallel. M2's "no-scripting" path unblocks M6/M7 fastest. M3/M4 can run in parallel after M1. M5 after M1.

## Explicitly deferred past beta
Physics (PhysX integration), standalone packaging/cook, profiler UI, crash minidumps, networking/nav/save/localization/VFX, Lua & XGraph scripting, terrain visual completion. Tracked in `STABLE_RELEASE_GAP_REPORT.md`.
