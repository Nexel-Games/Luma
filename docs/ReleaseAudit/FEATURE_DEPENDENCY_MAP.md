# Luma Engine — Feature Dependency Map

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

Revision `bee080c4`. Shows what depends on what, and the order to address blocked/incomplete work.

## Layered dependency stack (bottom = foundation)

```
L0 Foundation   Core · Memory · Math · VFS · Serialization/Reflection · Jobs · Tasks · Platform · Build
                        │
L1 RHI/Render   RHI → Vulkan foundation → GPU resources → Shaders/ShaderCompiler
                        │                         │
L2 Render feat  Deferred renderer → Lighting(dir/point/spot/shadow) → Clustered cull
                → Area lights → SkyLight(SH/IBL) → Post-process(Bloom/SSAO/TAA/Grade)
                        │
L3 Content      Asset registry/GUID → AssetImport → Mesh/Texture/SkeletalMesh/Animation assets
                → Material(core→graph→compiler→GLSL→SPIR-V)
                        │
L4 Scene/Run    ECS/Components/Reflection → Scene serialization → Hierarchy → Prefabs
                → Camera component → Animation runtime(instance/graph/state machine)
                        │
L5 Editor/UI    Slate(widgets/docking/theme) → Panels(Viewport/Outliner/Inspector/
                ContentBrowser/Console/Import/MaterialEditor) → Gizmo → GraphEditor
                → ProjectBrowser → Play mode(PIE+runner)
                        │
L6 Extensibility Plugin framework(discovery/manifest/DLL/lifecycle) → example plugins
                → CodeEditor/ScriptSystem(Python material) → Canvas UI
                        │
L7 Production   Packaging/cook · Profiler UI · Crash reporting · Docs
```

## Key dependency facts
- **Everything renders through RHI** (architecture rule upheld): feature modules feed data; no direct Vulkan from gameplay. Keeps L2 swappable.
- **Material graph → compiler → ShaderCompiler → renderer** is a complete chain (L1–L3), all unit-tested. No missing link.
- **Animation runtime (L4) depends on** skeletal mesh + animation assets (L3) — both present. The Animation *Blueprint editor UI* depends on GraphEditor (L5), which exists but is not fully wired into every editor.
- **Material visual node editor** depends on GraphEditor (L5, present) + MaterialBridge (present) — the remaining work is UI wiring, not new tech.
- **Terrain (Exp)** depends on a dedicated Vulkan splat shader (L2, not yet wired) and terrain-asset persistence (L3) — the two unfinished links per STATUS.md.

## Blocked-work ordering (do in this order)

1. **Stabilize the branch (unblocks everything):** fix/stale-update the 5 failing tests (P2-1..P2-3), verify icon atlas (B2). → clean `main` baseline.
2. **Live-verification pass E1–E8** (RELEASE_BLOCKERS). This converts the large UNVERIFIED band into COMPLETE/BROKEN and is the single highest-leverage action.
3. **Scope decision on gameplay scripting (B1).** If in scope: native `ScriptComponent` lifecycle (depends only on Scene L4 + Jobs) — smallest viable gameplay path; Lua/XGraph are post-beta.
4. **Camera play-wiring (F22)** — depends on Play mode (present). Small, unblocks correct PIE.
5. **Content Browser async skeletal thumbnails (P2-1)** — depends on Tasks (present).
6. **Beta docs + example project (B3)** — depends on nothing; can proceed in parallel.
7. **Post-beta deferred:** Physics abstraction+backend (new L4 subsystem, PhysX vendored) → packaging/cook (L7) → profiler/crash (L7) → networking/nav/save (new L4+).

## No circular dependencies found
The module graph is acyclic along L0→L7. Editor-only code does not leak into runtime modules (RHI isolation + module boundaries hold), per source review.
