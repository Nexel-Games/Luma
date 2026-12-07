# Luma Engine — Engine Feature Inventory

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

- **Audit date:** 2026-11-30
- **Revision audited:** `bee080c4` (branch `feature/lighting-foundation`)
- **Target platform:** Windows 11 x64, Vulkan 1.3 (SDK 1.4.341.1), MSVC C++20, CMake + Ninja Multi-Config
- **Method:** source inspection + CMake/module map + full unit-test run (`LumaTests.exe`, Development) + binary presence. Interactive editor workflows were **not** driven in this non-interactive session; such items are marked UNVERIFIED in the matrix.

> **Headline:** The repository is materially **more complete than its own `GOAL.md` tracker states.** GOAL.md's "current repository map" lists ~15 modules; the tree actually contains ~40 engine/editor modules. Multiple subsystems GOAL.md marks `TODO` (post-processing, animation, plugins, clustered/area lighting) are implemented and unit-tested. Treat GOAL.md as stale for status; the code is the source of truth (as its own preamble instructs).

## Scale (source lines, excl. ThirdParty/build/generated)

| Area | Files | Lines |
|---|---|---|
| Engine | 466 | 69,507 |
| Editor | 127 | 38,486 |
| Tests | 166 | 27,944 |
| Runtime (Sandbox) | 2 | 240 |
| Plugins (examples) | 5 | 311 |

TODO/FIXME/STUB/placeholder markers across Engine+Editor: **63** (low for ~108k LOC).

## Engine modules (`Engine/<Module>`, lines)

| Module | Lines | Role |
|---|---|---|
| Rendering | 17,851 | RHI + Vulkan deferred renderer, post-process, clustered lighting, shaders, shader compiler, settings |
| UI | 10,083 | Luma Slate (immediate-mode UI, docking) + UI/Runtime (Canvas) |
| Material | 7,669 | Material assets, graph, expression registry, GLSL compiler, preshaders |
| Scene | 7,062 | EnTT ECS, components, reflection, serialization, hierarchy, prefabs, animation graph/state machine runtime |
| Asset | 6,787 | Asset registry, GUIDs, scanner, skeletal mesh/animation/thumbnail renderers |
| AssetImport | 5,442 | Interchange-style translators/pipelines/factories (glTF/FBX/OBJ, images, audio) |
| Plugins | 4,708 | Plugin framework: discovery, manifest, descriptor, DLL module loading, packaging, wizard |
| Core | 2,471 | Types, assert, log, config, events, layers, app loop, memory (arena/pool/tracking) |
| Terrain | 1,260 | Tiled landscape data model, IO (.lterrain), LOD mesh, streaming policy, brushes (**active WIP**) |
| Rig | 1,139 | Bone mapping, retarget, soft-FK, rig math (LumaRig integration) |
| Serialization | 857 | SerialValue tree, JSON reader/writer, reflection registry |
| VFS | 821 | Virtual file system, mounts, file watcher |
| Platform | 719 | GLFW window backend (hidden), process, cursor |
| Math | 602 | Vec/Mat/Quat/Geometry/MathUtils |
| Profiling | 545 | Profiling counters/UI scaffolding |
| Project | 480 | `.luma` project load/save |
| Jobs | 361 | Job system (worker threads) |
| Tasks | 333 | Background task manager (editor-facing) |
| Audio | 317 | miniaudio decode + editor preview |

## Editor modules (`Editor/<Module>`)

Framework, LumaEditor (main screen), ProjectBrowser, Gizmo, GraphEditor (generic node-graph), MaterialEditors, MaterialBridge, CanvasEditor (UI canvas), CodeEditor (+ ScriptSystem, Python backend), AssetWindows, Plugins (plugin manager window).

**Panels:** Viewport, WorldOutliner, Inspector, ContentBrowser, Console, ImportDialog, MaterialEditor, Landscape, Preferences, ProjectSettings, BackgroundTasks, FileSystemTree.

## Third-party dependencies (`ThirdParty/`)

- **Wired & used:** assimp (import), entt (ECS), glm (math interop), miniaudio (audio), stb/tinyexr/miniz (images), LumaRig (rigging), ImGuizmo, shaderc (via ShaderCompiler), Catch2 (tests), GLFW (FetchContent).
- **Vendored but NOT integrated:** **PhysX** (no physics module, not in CMake, no tests), **lua-5.5.1** (no `lua_State`/`luaL_` usage anywhere, not in CMake).

## Major feature systems discovered (grouped)

**Rendering:** deferred Vulkan renderer (G-buffer); clustered froxel light culling (`cluster_build.comp`, `light_cull.comp`); LTC-free area lights (sphere/tube/rect, `Lighting/LtcAreaLight`); directional shadow maps (PCF); SH skylight capture/filter (`SkyLight/`, `skylight_*.comp`); post-process graph with Bloom, SSAO, TAA, Color Grade, tonemap; MSAA; analytic Preetham sky; quality tiers/negotiation.

**Materials:** PBR material assets (`.lmat` v4) + instances (`.lmatinst`); node-graph model + expression registry (102+ expressions); GLSL compiler (constant folding, preshaders, static switches, functions, parameter collections); shading models (DefaultLit/Unlit/Subsurface/ClearCoat/TwoSidedFoliage); runtime GLSL→SPIR-V (shaderc, disk cache); **Landscape material expressions (active WIP, uncommitted)**; Python material-generation backend (subprocess).

**Scene/Runtime:** EnTT ECS; reflected components (auto-serialize + inspector); scene serialization (JSON); transform hierarchy; prefabs; **Play mode (PIE)** — `BeginPlay`/`StopPlay`/`Step` + scene runner; entity templates.

**Animation:** skeletal mesh + animation assets; Animation Blueprint graph + compiler; state machine nodes; pose blending; animation instance/system runtime. (Luma Animation Blueprint Graph — "LABG", documented in `docs/LABG_*`.)

**Rigging:** Rig module (bone mapping, retarget, soft-FK) + RigBuilder editor plugin + RigBuilderWindow.

**Terrain/Landscape:** tiled heightmap/weightmap data model, `.lterrain` IO, LOD mesh, streaming policy, brush math, Manage/Sculpt/Paint editor panel (**active multi-session WIP**; splat shader + asset-handle persistence not yet wired).

**Editor:** dockable Slate workspace; viewport/outliner/inspector/content-browser/console; import dialog; material editor; generic graph editor; code editor with script system; canvas (UI) editor; plugin manager; preferences; project settings.

**Asset pipeline:** registry + GUIDs + scanner; import translators/pipelines/factories; `.meta` sidecars; reimport + source-watch; async import on job system; thumbnails (mesh/material/image/audio/skeletal).

**Plugins:** `.lplugin` manifests; discovery/resolution/dependency; DLL module load/unload; lifecycle; content mounts; packaging; creation wizard; two example plugins (RigBuilder, SampleSpinner) compiled to Win64 DLLs.

**UI Canvas:** canvas asset + runtime + editor + layout/typography (Phase-12 "Canvas UI Framework").

**Foundation:** Core (memory tracking, events, layers, config), VFS, Serialization/reflection, Math, Jobs, Tasks, Profiling.

## Advertised-but-absent / vendored-only

- **Physics (CRXSH):** PhysX vendored, **not integrated**. No physics world/body/collider in engine code.
- **Lua scripting:** vendored, **not integrated**.
- **Python scripting:** present but **scoped to editor-side material generation** (subprocess), not gameplay runtime — matches documented intent.
- **XGraph (visual scripting):** **not found** anywhere in the tree.
- **Gameplay C++ scripting / unified scripting API:** no `ScriptComponent` runtime binding found; code editor manages script files but there is no gameplay execution binding.
- **Standalone game packaging / cook:** not implemented (Phase 8 TODO).
- **Networking, navigation/AI, save-game, localization, VFX/particles:** not found as implemented subsystems.

See `FEATURE_VERIFICATION_MATRIX.md` for per-feature status and evidence.
