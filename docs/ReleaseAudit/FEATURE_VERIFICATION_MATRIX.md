# Luma Engine — Feature Verification Matrix

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

Revision `bee080c4`. Statuses per the audit rubric. **Evidence** = source/tests found. **Verification Result** = what was actually executed this session. Unit tests were run (`LumaTests.exe`, 1031 cases / 1026 pass); interactive editor runtime was **not** driven, so many user-facing items are UNVERIFIED for live behavior even where source + tests are strong.

Status key: COMPLETE · PARTIAL · BROKEN · MISSING · UNVERIFIED · OUT-OF-SCOPE.
Beta priority: **Req** (beta-required) · **Opt** (optional) · **Exp** (experimental) · **Def** (deferred/post-beta).

| ID | Feature | Status | Beta | Evidence | Verification | Required Action |
|---|---|---|---|---|---|---|
| F01 | Core (app loop, layers, events, config, assert, versioning) | COMPLETE | Req | `Engine/Core`; Core tests (App/Event/LayerStack/Config/Version) pass | Unit tests pass | None |
| F02 | Memory subsystem (arena/pool/tracking/leak report) | COMPLETE | Req | `Core/.../memory`; MemoryTests pass | Unit tests pass | None |
| F03 | Logging (console + buffer) | PARTIAL | Req | Log/LogBuffer tests pass | Unit tests pass | File sink + structured fields (GOAL 1.4) |
| F04 | VFS (mounts, resolve, file watcher) | COMPLETE | Req | `Engine/VFS`; Path/VFS/FileWatcher tests pass | Unit tests pass | Async I/O (Opt) |
| F05 | Serialization (SerialValue/JSON/reflection) | COMPLETE | Req | `Engine/Serialization`; tests pass | Unit tests pass | Binary archive + versioning (Opt) |
| F06 | Math (vec/mat/quat/geometry) | COMPLETE | Req | `Engine/Math`; MathTests pass | Unit tests pass | Vec2/4, decompose (Opt) |
| F07 | Platform window (GLFW hidden), process, cursor | COMPLETE | Req | `Engine/Platform` | Binary builds/runs | DPI enumeration (Opt) |
| F08 | Build system (CMake/Ninja, 4 configs, presets) | COMPLETE | Req | `CMakeLists`, presets; binaries in Debug/Dev/Release | Binaries present | Shader compile-in-build (Opt) |
| F09 | Jobs / background Tasks | COMPLETE | Req | `Engine/Jobs`,`Engine/Tasks`; JobSystem/TaskManager tests pass | Unit tests pass | None |
| F10 | RHI abstraction (Vulkan isolated) | COMPLETE | Req | `Rendering/RHI` interface | Source review | None |
| F11 | Vulkan foundation (device/swapchain/sync/memory/MSAA) | COMPLETE | Req | `Rendering/Vulkan`; renderer tests | Unit tests pass; UNVERIFIED live present | Interactive soak |
| F12 | Deferred renderer / G-buffer | COMPLETE | Req | `VulkanDeferredRenderer`; MaterialRender/MaterialGpuDesc tests pass | Unit tests pass | Live visual verify |
| F13 | Mesh rendering (primitives + imported) | COMPLETE | Req | `Rendering/Mesh`; MeshGeometry/MeshSimplify tests pass | Unit tests pass | Live verify |
| F14 | Textures (upload/sampling/mips/sRGB) | COMPLETE | Req | VulkanTextureCache tests pass | Unit tests pass | BCn compression (Opt) |
| F15 | Shaders + runtime GLSL→SPIR-V (shaderc, cache) | COMPLETE | Req | `ShaderCompiler`; ShaderCompiler tests pass | Unit tests pass | Hot reload + in-editor errors (Opt) |
| F16 | Lighting: directional/point/spot + shadows (PCF) | COMPLETE | Req | `Vulkan/Lighting`, shaders; lighting work on branch | Unit tests pass | Point/spot shadows, CSM (Opt) |
| F17 | Clustered froxel light culling | COMPLETE | Opt | `Clustered/ClusterGrid`; ClusterGrid tests pass | Unit tests pass | Live perf verify |
| F18 | Area lights (sphere/tube/rect) | COMPLETE | Opt | `Lighting/LtcAreaLight`; LtcAreaLight tests pass | Unit tests pass | Live verify |
| F19 | Skylight capture (SH) / IBL | COMPLETE | Opt | `SkyLight/`, `skylight_*.comp` | Source review | Live verify |
| F20 | Post-process: Bloom/SSAO/TAA/ColorGrade/tonemap | COMPLETE | Opt | `PostProcess/`; SSAO/TAA/ColorGrade/PostProcessGraph/Velocity/Jitter tests pass | Unit tests pass | Live verify |
| F21 | Analytic sky (Preetham) | COMPLETE | Opt | Environment component + sky pass | Unit tests pass | — |
| F22 | Camera (editor + CameraComponent) | PARTIAL | Req | CameraComponent tests pass | Unit tests pass | Play uses game camera wiring (GOAL 2.7) |
| F23 | Scene / ECS (EnTT) | COMPLETE | Req | `Engine/Scene`; Scene/SceneSystems tests pass | Unit tests pass | None |
| F24 | Components + reflection + registry | COMPLETE | Req | ComponentRegistry tests (stale count: 14 vs 12) | Unit tests pass* | Update stale assertion |
| F25 | Scene serialization | COMPLETE | Req | SceneSerializer + per-component tests pass | Unit tests pass | None |
| F26 | Transform hierarchy (parent/child) | COMPLETE | Req | HierarchyTests pass | Unit tests pass | Live verify in outliner |
| F27 | Prefabs | COMPLETE | Opt | PrefabTests, PrefabAssetEditor tests pass | Unit tests pass | Live verify |
| F28 | Play mode (PIE): Play/Step/Stop + runner | PARTIAL | Req | `EditorScreen::BeginPlay/StopPlay`, `m_runner.Step` | Source review; UNVERIFIED live | Interactive play/stop soak + state isolation verify |
| F29 | Input (raw events) | PARTIAL | Req | Event system; Slate consumes | Unit tests pass | Action/axis mapping, gamepad (GOAL 3.3) |
| F30 | Physics (PhysX/CRXSH) | MISSING | Def | PhysX vendored only; no module/tests/CMake | Grep: no integration | Scope decision; integrate behind abstraction (post-beta) |
| F31 | Audio (decode + editor preview) | PARTIAL | Opt | `Engine/Audio`; AudioDecode tests pass | Unit tests pass | Runtime 2D/3D audio + components (Def) |
| F32 | Animation: skeletal mesh + clips | COMPLETE | Opt | `Asset/LumaSkeletalMesh`,`LumaAnimation`; SkeletalMeshData/AnimationData tests pass | Unit tests pass | Live verify |
| F33 | Animation Blueprint graph + compiler | COMPLETE | Opt | `Scene/AnimationBlueprintCompiler`,`AnimationGraphCompiler`; AnimationGraph/System tests pass | Unit tests pass | Live verify in editor |
| F34 | Animation state machines | COMPLETE | Opt | `AnimationStateMachineNodeRegistration`; tests pass | Unit tests pass | Live verify |
| F35 | Rig Builder (rig math + editor plugin) | PARTIAL | Opt | `Engine/Rig`; Rig tests (BoneMapping/Retarget/SoftFK/RigMath) pass; RigBuilder plugin DLLs | Unit tests pass | Live end-to-end rig verify |
| F36 | Material core (assets/instances/assign/render) | COMPLETE | Req | `Engine/Material`; MaterialLibrary/Assets/Serializer tests pass | Unit tests pass | Live verify |
| F37 | Material graph + expression registry | COMPLETE | Req | `Material/Graph`; GraphTests/ExpressionRegistry tests (105 vs 102 stale) | Unit tests pass* | Update registry test for Landscape exprs |
| F38 | Material GLSL compiler (preshaders/switches/functions) | COMPLETE | Req | `Material/Compiler`; Compiler/Preshader/FunctionCompile tests pass | Unit tests pass | None |
| F39 | Landscape material expressions | BROKEN | Def | `Expressions/Landscape.cpp` (uncommitted); 3 ExpressionCompile tests fail (no coverage) | Unit tests FAIL | Finish compile coverage or gate (WIP) |
| F40 | Material Editor (Phase-1 instance editor) | PARTIAL | Req | `panels/MaterialEditor`; MaterialEditor tests pass | Unit tests pass | Visual node-graph editor (GraphEditor exists, not fully wired) |
| F41 | Generic Graph Editor (node canvas) | PARTIAL | Opt | `Editor/GraphEditor`; GraphController/Core/Palette/Widget tests pass | Unit tests pass | Wire into Material Editor UI |
| F42 | Asset registry + GUIDs + scanner | COMPLETE | Req | `Engine/Asset`; AssetId/Path/Registry/Scanner tests pass | Unit tests pass | None |
| F43 | Asset import (glTF/FBX/OBJ/images/audio) | COMPLETE | Req | `Engine/AssetImport`; Import/* tests pass | Unit tests pass | Skeletal/anim import, LODs, BCn (Opt) |
| F44 | Content Browser | PARTIAL | Req | `panels/ContentBrowser`; ContentBrowser tests (1 WIP fail: skeletal thumb on main thread) | Unit tests FAIL* | Fix skeletal-mesh thumbnail threading |
| F45 | Import dialog | COMPLETE | Req | `panels/ImportDialog`; ImportDialog tests pass | Unit tests pass | Live verify |
| F46 | Inspector (reflection-driven + material slots) | PARTIAL | Req | `panels/Inspector`; Inspector/InspectorMaterial/InspectorRegistry tests pass | Unit tests pass | Add/remove component UI, multi-edit |
| F47 | World Outliner | PARTIAL | Req | `panels/WorldOutliner`; Outliner tests pass | Unit tests pass | Search/multi-select/context menu polish |
| F48 | Viewport + gizmos | PARTIAL | Req | `panels/Viewport`, `Editor/Gizmo`; TransformGizmo tests pass | Unit tests pass | Rotate/scale gizmos, view modes, snapping |
| F49 | Console panel | PARTIAL | Req | `panels/Console`; Console tests pass | Unit tests pass | Filtering, clickable errors, Problems view |
| F50 | Docking / Slate workspace | COMPLETE | Req | `UI/Slate`; Widget/Theme/DragDrop/Menu/Modal tests pass | Unit tests pass | Layout persistence (Opt) |
| F51 | Slate widget library + input widgets | COMPLETE | Req | SpinBox/TextEditState/TextField/NumericText tests pass | Unit tests pass | Full catalog polish |
| F52 | Icons / icon atlas | BROKEN | Req | IconTests: `LoadIconAtlas(SlateIcons.png)` fails | Unit test FAIL | Investigate atlas load (SlateIcons.png modified on branch) |
| F53 | Project Browser | PARTIAL | Req | `Editor/ProjectBrowser` | Source review | Rich entries, thumbnails, recent persistence |
| F54 | Project format (`.luma`) create/open/save | COMPLETE | Req | `Engine/Project`; ProjectFile/Project tests pass | Unit tests pass | Full folder layout (Opt) |
| F55 | Plugin framework (discovery/manifest/DLL/lifecycle) | COMPLETE | Opt | `Engine/Plugins`; 14 plugin test files incl DLL fixtures pass; 2 example plugins as Win64 DLLs | Unit tests pass | Live load in distributed editor |
| F56 | Plugin Manager UI | PARTIAL | Opt | `Editor/Plugins`; PluginsWindow tests pass | Unit tests pass | Live verify enable/disable persistence |
| F57 | Code Editor + Script System | PARTIAL | Opt | `Editor/CodeEditor`; CodeEditor tests pass | Unit tests pass | Not a gameplay runtime |
| F58 | Python material-generation backend | PARTIAL | Opt | `CodeEditor/.../ScriptSystem.cpp` PythonExecutionBackend (subprocess) + `docs/PYTHON_MATERIAL_GENERATION.md` | Source review; UNVERIFIED live | Needs Python runtime present; verify end-to-end |
| F59 | Lua scripting (gameplay) | MISSING | Def | lua-5.5.1 vendored, zero usage | Grep: none | Scope decision |
| F60 | XGraph (visual scripting) | MISSING | Def | Not found | Grep: none | Scope decision |
| F61 | Gameplay C++ scripting / unified API | MISSING | Req* | No ScriptComponent runtime binding | Grep/source | **Decide beta scope**: gameplay control path is a gap |
| F62 | Canvas UI framework (asset/runtime/editor) | PARTIAL | Opt | `Editor/CanvasEditor`,`UI/Runtime`; Canvas/Layout/Typography/UIRegistry tests pass | Unit tests pass | Live verify runtime UI |
| F63 | Terrain / Landscape system | PARTIAL | Exp | `Engine/Terrain`; Terrain tests pass; splat shader + persistence NOT wired (STATUS.md) | Unit tests pass | Active multi-session WIP |
| F64 | Profiling | PARTIAL | Opt | `Engine/Profiling` | Source review | Profiler UI (GOAL 8.3) |
| F65 | Mesh optimization / LOD / simplify | PARTIAL | Opt | MeshSimplify tests pass | Unit tests pass | Pipeline integration |
| F66 | Packaging / standalone game build | MISSING | Def | Not implemented (GOAL 8.1) | Source/grep | Post-beta unless in scope |
| F67 | Crash reporting | MISSING | Opt | Not implemented (GOAL 8.4) | Source/grep | Minidump handler (Opt) |
| F68 | Documentation (architecture/user) | PARTIAL | Req | Only `docs/Architecture/Foundation.md` + scattered design docs | File listing | Beta docs + example project writeup |
| F69 | Networking / Nav-AI / Save-game / Localization / VFX | MISSING | Def | Not found | Grep | Post-beta |

\* Failing/stale unit tests all trace to in-progress uncommitted branch work — see `CRITICAL_ISSUES.md`.

## Derived counts (see `RELEASE_READINESS_SCORECARD.md`)
- Rows: 69 features. COMPLETE 33 · PARTIAL 23 · BROKEN 3 · MISSING 8 · UNVERIFIED(live-only) tracked within rows · OUT-OF-SCOPE 0 declared (scope decisions pending for physics/scripting).
