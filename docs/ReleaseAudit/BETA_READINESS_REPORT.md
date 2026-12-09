# Luma Engine 1.0 Beta — Readiness Report

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

- **Audit date:** 2026-11-30 · **Revision:** `bee080c4` (`feature/lighting-foundation`)
- **Target:** Windows 11 x64, Vulkan 1.3
- **Verdict:** **INSUFFICIENT EVIDENCE for a final READY/NOT-READY call** from a non-interactive audit, leaning **close to beta on implemented surface** but gated on (1) one scope decision and (2) a live-verification pass. See reasoning below.

## What this audit could and could not do
- **Could:** inventory the full source tree, map modules, run the complete unit-test suite (1026/1031 cases pass), confirm binaries build, and verify integration points by source.
- **Could not:** drive the editor interactively (headless/non-interactive session). Live stability, play-mode, and visual-render correctness are therefore UNVERIFIED and must be confirmed via `RELEASE_BLOCKERS.md` items E1–E8 before a formal verdict.

## Beta minimum scope vs. current state

| Beta requirement | State | Evidence |
|---|---|---|
| Reliable editor startup | Evidenced, live-unverified | Editor binary builds; needs E1 soak |
| Project create / open / save | **COMPLETE** | Project tests pass (F54) |
| Scene editing | **COMPLETE (core)** | Scene/serializer/hierarchy tests (F23–F26) |
| Reliable asset management | **PARTIAL** | Registry/import/import-dialog pass; Content Browser has 1 WIP fail (F42–F45) |
| Rendering + viewport nav | **COMPLETE (core)**, live-unverified | Deferred renderer + 24 render tests (F11–F21) |
| Basic lighting | **COMPLETE** | Dir/point/spot/shadow + clustered + area (F16–F19) |
| Material creation + assignment | **COMPLETE** | Full graph→compiler→render chain, 14 tests (F36–F38) |
| Object/component architecture | **COMPLETE** | ECS + reflection + registry (F23–F24) |
| Reliable Play Mode | **PARTIAL** | PIE present; isolation/leaks unverified (F28) |
| Core scripting / gameplay path | **MISSING** | No gameplay scripting runtime (F61) — **scope decision** |
| Animation playback (if advertised) | **COMPLETE (core)**, live-unverified | Anim BP + state machines + skeletal (F32–F34) |
| Plugin loading (if ships) | **COMPLETE**, live-unverified | DLL plugin framework + 2 example plugins (F55) |
| Repeatable builds + distribution | **PARTIAL** | Builds repeatable; no standalone packaging; distribution untested (F08/F66) |
| Critical crash/data-loss resolved | **UNVERIFIED** | No P0 seen; not soak-tested |
| Basic docs + example project | **PARTIAL** | Thin docs; TestProject exists (F68) |

## Assessment
The engine is **substantially built and unit-test-healthy** — far beyond what `GOAL.md` advertises. The authoring loop (project → scene → import → material → lighting → render → play) exists end-to-end in source and passes unit tests. The beta question is therefore **not "is the technology there"** (largely yes) but:

1. **One scope decision:** does beta advertise gameplay scripting? If yes, it needs a minimal native `ScriptComponent` path first (B1). If no, scope beta explicitly as an *authoring + play-preview* environment.
2. **Live verification (E1–E8):** convert the large "implemented but interactively unverified" band into confirmed PASS/FAIL. This is the gating activity.
3. **Productization:** a documented example project, install/overview docs, and one clean out-of-tree distribution test.

## Feature classification for beta
- **Beta-required & evidenced-complete:** Core, memory, VFS, serialization, math, build, RHI/Vulkan, deferred render, lighting, materials (core+graph+compiler), ECS/components, scene serialization, hierarchy, asset registry+import, import dialog, Slate/docking/widgets, project format.
- **Beta-required & partial:** camera play-wiring, play mode (verify), content browser (fix thumbnails), inspector/outliner/viewport/console polish, icons (fix), project browser, logging, input, docs.
- **Optional (ship if ready):** clustered/area/sky lighting, post-process stack, prefabs, animation, rigging, plugins, canvas UI, graph editor, python material gen, mesh LOD.
- **Experimental:** terrain/landscape (active WIP).
- **Deferred (post-beta):** physics, packaging, crash reporting, networking/nav/save/localization/VFX, Lua/XGraph scripting.

See `BETA_COMPLETION_ROADMAP.md` for the ordered plan and `RELEASE_READINESS_SCORECARD.md` for counts.
