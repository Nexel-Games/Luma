# Luma Engine — Critical Issues

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

Revision `bee080c4` (branch `feature/lighting-foundation`). Severity: **P0** crash/data-loss/startup/distribution · **P1** required beta workflow broken · **P2** important non-blocking · **P3** polish/future.

## Test-suite evidence
`LumaTests.exe` (Development): **1031 cases, 1026 passed, 5 failed; 57,079 assertions, 7 failed.** Every failure traces to **uncommitted in-progress work on this branch** (Landscape material expressions, new rig/lighting components, skeletal-mesh thumbnails, icon atlas), not to core architecture. The feature branch is mid-flight; `main` is the release reference.

---

### P0 — none confirmed
No reproducible crash, data-loss, or startup/distribution-blocking defect was observed this session. Engine, Editor, and Tests binaries build and the test binary runs to completion. (Interactive editor stability was **not** soak-tested — see RELEASE_BLOCKERS.md "insufficient evidence" items before declaring P0-clear.)

### P1 — required beta workflow gaps

**P1-1 · No gameplay scripting / gameplay-control path.** `ScriptComponent` runtime binding, Lua integration (vendored, unused), and XGraph are absent; Python is editor-material-only. If the beta advertises "make a game / gameplay logic," there is no supported scripting path. *Impact:* Phase-13 gameplay execution cannot run user logic. *Action:* decide beta scope — either (a) ship a minimal native `ScriptComponent` lifecycle path, or (b) explicitly scope beta as "scene/asset/material authoring + play-mode preview, no scripting yet." Evidence: `F61`, `F59`, `F60`.

**P1-2 · Play-mode reliability unverified.** PIE exists (`EditorScreen::BeginPlay/StopPlay/Step`, `m_runner`) but play→stop state isolation, repeat-play leaks, and runtime camera wiring (F22) were not verified. *Action:* interactive soak: repeated Play/Stop, confirm authored scene restored, no leaks. Evidence: `F28`.

**P1-3 · Icon atlas load fails in test.** `IconTests` — `LoadIconAtlas(.../SlateIcons.png)` returns false. `SlateIcons.png` is modified on this branch. If this reflects a real load failure (not a headless-renderer test artifact), toolbar/outliner icons break in the editor. *Action:* verify icon atlas loads in a live editor; fix the PNG/loader if broken. Evidence: `F52`.

### P2 — important, non-blocking

**P2-1 · Content Browser generates skeletal-mesh thumbnails on the main thread.** `ContentBrowserTests(460)`: `GeneratesOnMainThread("SK_Hero.lskmesh")` is true — can hitch the UI on skeletal assets. From in-progress skeletal-mesh work. *Action:* route `.lskmesh` thumbnails through the async budget like other types. Evidence: `F44`.

**P2-2 · Landscape material expressions lack compile coverage (3 failing tests).** `ExpressionCompileTests` fails for `LandscapeAutoLayerWeights`, `LandscapeLayerBlend`, `LandscapeLayerCoords`. Active WIP; these expressions are not yet proven to compile. *Action:* add compile coverage or gate the expressions until covered. Evidence: `F39`.

**P2-3 · Stale test assertions (2).** `ComponentRegistryTests` expects 12 built-ins, finds 14; `ExpressionRegistryTests` expects 102, finds 105. New (correct) registrations; the tests are behind. *Action:* update expected counts. Evidence: `F24`, `F37`.

**P2-4 · GOAL.md tracker is stale.** It marks implemented+tested systems (post-process, animation, plugins, clustered/area lighting, terrain, canvas, code editor) as TODO. Misleads planning and new contributors. *Action:* reconcile GOAL.md status markers against this audit. 

**P2-5 · Documentation thin.** Only `docs/Architecture/Foundation.md` exists; no per-subsystem or user docs. *Action:* minimum beta doc set (install, editor overview, material/animation/import, known limitations). Evidence: `F68`.

### P3 — polish / future
- Log file sink + structured fields (F03); shader hot-reload + in-editor compile errors (F15); rotate/scale gizmos + viewport view modes/snapping (F48); input action mapping + gamepad (F29); layout persistence (F50); Plugin Manager live persistence (F56); profiler UI (F64); crash reporting (F67).
- Deferred subsystems (post-beta): physics (F30), packaging (F66), networking/nav/save/localization/VFX (F69).

## Cross-cutting note
The genuine **blocking** uncertainties are not code defects but **unverified interactive runtime** (editor stability, play-mode, live render correctness) which this non-interactive audit could not exercise. See RELEASE_BLOCKERS.md.
