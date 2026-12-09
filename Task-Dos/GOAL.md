# Luma Engine — Master Goal & Implementation Tracker

> The single source of truth for **what we are building, in what order, and how far
> along each piece is.** Any agent (or human) should be able to open this file, find
> the next unchecked task, read its acceptance criteria, and start building without
> re-deriving context.

**Vision:** evolve the existing, working Luma Engine into a complete, production-grade
3D game engine and editor — the full *create → edit → test → debug → package → ship*
workflow — with its own custom **Luma Slate** UI framework, capable of eventually
standing alongside Unreal and Unity, while keeping its own premium/technical/minimal
identity.

**Prime directive:** `PRESERVE → IMPROVE → EXTEND → REFACTOR (when justified) → ADD WHAT'S MISSING`.
We do **not** rebuild. One authoritative implementation per subsystem. Stay buildable
and runnable at every step.

---

## How to use this file

1. **Find the next task.** Work top-down: Phase 1 → 8. Within a phase, finish a
   sub-phase before moving on unless a dependency forces otherwise.
2. **Before starting a task**, read its **Deliverables** and **Definition of Done (DoD)**.
   Confirm the thing doesn't already exist (audit the code — see the current status
   markers, but the code is the real source of truth).
3. **While working**, keep the build green. Compile → fix → run → verify after each
   meaningful change. Never batch hundreds of untested changes.
4. **When a task is done**, flip its box to `[x]`, update the sub-phase status marker,
   and add a dated one-line note in that sub-phase's **Log**.
5. **Classify every change** as one of: `VISUAL · BUG FIX · REFACTOR · EXTENSION ·
   NEW SYSTEM · PERFORMANCE · ORGANIZATION`. Prefer the first ones over rewrites.

### Status legend
- `✅ DONE` — implemented, builds, verified working.
- `🟡 PARTIAL` — foundation or a subset exists; explicitly listed gaps remain.
- `🔲 TODO` — not started.
- `[x]` / `[ ]` — individual task done / not done.

### Definition of "production-grade" (applies to every subsystem)
Clear ownership · defined interface/API · proper lifecycle (init/shutdown) ·
error handling (no silent failures) · logging · serialization where relevant ·
tests for critical paths · editor integration where relevant · documented in
`docs/Architecture/`. **No fake implementations** (no pretend asset loading, fake
compilation, stub Vulkan resources) unless clearly marked as temporary scaffold.

---

## Architecture ground rules (do not violate)

- **Vulkan stays isolated** behind the `Luma::RHI` interface. Feature modules feed the
  renderer data through the RHI; they never call Vulkan directly.
- **Every feature is its own module/folder + public API** under `Engine/<Area>/<Module>`
  with `include/Luma/<Module>` + `src/`. `.cpp` grouped by subsystem, not a flat `src/`.
- **Luma Slate is reusable** — not hard-coded to the editor. Project Browser, editor
  panels, and future tools all consume the same Slate widgets, tokens, and Inter typography.
- **Inter** is the one primary UI font across the entire product; monospace only for
  console/code/logs.
- **The Project Browser and the Editor must feel like one product** — same design tokens.

---

## Current repository map (as audited)

```
Engine/Core/        ✅ types, assert, log, config(INI), events, layers, app loop, timestep, memory (Alloc/Arena/Pool/Track)
Engine/Math/        🟡 single Math.h (vec/mat/transform); no full math lib yet
Engine/Platform/    ✅ Window (GLFW backend hidden), Process, Cursor
Engine/Project/     🟡 Project load/save (.luma); needs full project format
Engine/Scene/       🟡 EnTT ECS + Name/Transform/MeshRenderer/Light/Environment
Engine/Rendering/RHI/     ✅ abstract Renderer interface (header)
Engine/Rendering/Vulkan/  ✅ instance→device→swapchain→memory→shader→texture; scene/sky/grid/UI passes
Engine/Rendering/Mesh/    🟡 primitive meshes + PBR material data
Engine/Rendering/Grid/    ✅ analytic infinite grid pass
Engine/UI/Slate/    🟡 Context, DrawList, Font, Image, DockSpace, Types (docking + theme)
Engine/UI/Runtime/  🟡 screen-space Canvas/HUD: .lcanvas assets, renderer, screen-space layout
Engine/UI/Scene/    🟡 CanvasComponent + CanvasSceneSystem (instantiates HUD on play)
Engine/VFS/         ✅ virtual file system, well-known mounts, poll file watcher (+tests)
Engine/Serialization/ 🟡 SerialValue tree + JSON archive + reflection/property registry
Engine/Input/       🟡 Enhanced-Input-style: actions/axes, bindings, devices (kbd/mouse/pad), rebinding, InputInstance/PlayerManager
Engine/CRXSH/       🟡 custom rigid-body SDK: bodies/colliders/solver, raycasts, triggers, joints, character controller, vehicle, heightfield, debug draw
Engine/Scene/Animation* 🟡 skeletal AnimationSystem/Graph/Instance, blueprint compiler, state machines, pose blending
Engine/Rig/         🟡 rig core, bone mapping, retargeting
Engine/XGraph/      🟡 node-graph gameplay scripting (state-machine / third-person / framework nodes)
Engine/Audio/       🟡 miniaudio decode + editor preview only (no runtime mixer)
Engine/AssetImport/ 🟡 Interchange-style import (glTF/FBX/OBJ, images, audio) + .meta + reimport
Engine/ProMesh/     🟡 editable mesh (verts/edges/faces), operations, primitives, picking, render mesh
Engine/Spline/      🟡 SplineComponent (Catmull-Rom tessellation)
Engine/Fluid/       🟡 Waterscape plugin: GPU PBF/shallow-water, spline water bodies (off by default)
Engine/ProjectSettings/ 🟡 extensible per-project settings registry (JSON-backed)
Engine/Packaging/   🟡 cook/stage standalone build + LumaBoot.json manifest (+smoke test)
Engine/Plugins/     🟡 compiled-in plugin registry + per-project enable + package policy
Editor/LumaEditor/  🟡 EditorScreen (viewport/outliner/inspector/console), splash, menu bar, ProMesh window
Editor/ProjectBrowser/ 🟡 project list + creation
Editor/Gizmo/       🟡 translate gizmo only
Runtime/Sandbox/    🟡 runtime host: mounts project, loads startup scene, runs SceneRunner, renders HUD (no world render yet)
Tests/              🟡 Core/Project/Serialization/Scene/Math/Slate/Memory/CRXSH/Packaging (Catch2 via ctest)
Templates/          🟡 4 thumbnails (Empty/FP/TP/TopDown); packages generate no content yet
Config/, Content/, Scripts/, cmake/, docs/
```

> Legacy milestone mapping: **M0–M2 complete**, and much of **M3** (mesh/PBR/lights/
> shadows/sky) plus early **M4/M5/M6** (ECS, Slate docking, editor panels, project
> browser) already exist. This tracker supersedes the old M0–M7 roadmap.

> **Status reconciliation (2026-12-07, source audit).** Many markers below are stale — the
> code is well ahead of them. Verified present in the current tree (treat as 🟡 PARTIAL
> pending build/runtime verification, **not** ✅):
> - **3.3 Input** — a full Unreal-"Enhanced-Input"-style module (`Engine/Input`): action/axis
>   assets, bindings, composites, interactions, processors, control schemes, conflict
>   detection, rebinding/overrides, keyboard/mouse/**gamepad** devices,
>   `InputInstance`/`PlayerManager`/context stack, serialization. (Not yet dispatched through
>   `InputInstance` in editor Play — PIE still uses raw keyboard/mouse.)
> - **3.4 Physics** — `Engine/CRXSH` now has raycasts/overlaps, trigger + collision events, a
>   kinematic **character controller**, **joints**, a **raycast vehicle**, physics **debug
>   draw**, and a **heightfield / Terrain Collider** (committed `c8db8804`, auto-added to
>   landscapes). Still missing: convex hulls derived from arbitrary mesh assets.
> - **3.6 Animation** — skeletal animation in `Engine/Scene` (AnimationSystem/Graph/Instance,
>   blueprint compiler, state machines, pose blending) + `Engine/Rig` (rig core, bone mapping,
>   retargeting) + CRXSH `AnimatedCharacter`.
> - **Scripting** — `Engine/XGraph` node-graph gameplay scripting (state-machine /
>   third-person / framework node libraries, type registry).
> - **5.4 Content Browser**, **5.8 Play/Simulation** (`SceneRunner` begin/tick/pause/step with
>   authoring-scene isolation), **2.7 Camera** (Play renders through the primary
>   `CameraComponent`; no default fly controller on it).
> - **New systems not previously tracked:** screen-space **Canvas / HUD UI**
>   (`Engine/UI/Runtime` + `Engine/UI/Scene`: `.lcanvas` assets, CanvasComponent, text
>   outline/shadow/background) — and it is the one thing the **standalone runtime now renders**
>   (`Runtime/Sandbox/main.cpp` composites HUD over the clear color); **ProMesh** in-editor
>   modeling (`Engine/ProMesh` + an Unreal Modeling-Mode panel); **Engine/Spline** (Catmull-Rom)
>   feeding Waterscape spline water bodies.
>
> **2026-12-08 — standalone world rendering landed:** `Runtime/Sandbox/main.cpp` now
> renders the 3D scene through the primary camera (shared `Engine/SceneRender` bridge →
> `BuildRuntimeSceneView` → `Renderer::RenderSceneSnapshot`, composited under the HUD),
> and registers XGraph + the Animation Blueprint system + input, so a packaged third-person
> level moves, follows (pure-XGraph spring-arm camera) and animates. See
> `Task-Dos/THIRD_PERSON_PLAYABLE_LEVEL.md` §7.
>
> Still genuinely missing/weak: exe-relative renderer asset paths (8.1) incl. staging cooked
> shaders next to the exe, a runtime **audio** engine, `InputInstance` dispatch in Play, and
> convex/mesh physics colliders. Beta-gating source of truth: `docs/ReleaseAudit/PUBLIC_BETA_ROADMAP.md`.

---
---

# PHASE 1 — FOUNDATION  ·  🟡 PARTIAL

**Goal:** rock-solid engine substrate everything else stands on. Mostly built; the
gaps are a real math library, an explicit memory subsystem, and a serialization core.

**Depends on:** nothing.
**Definition of phase done:** an app can boot, log, read/write layered config,
serialize/deserialize arbitrary reflected data, allocate through tracked allocators,
and all of it is covered by tests and builds in all four configs.

### 1.1 Core  ·  ✅ DONE
Application, EngineLoop, LayerStack, Event/Events, Timestep, Types, Version, Assert.
- [x] Application + engine loop + layer stack
- [x] Event system + typed events
- [x] Assertions (Debug/Development) and versioning
- [x] Strong type aliases (`Luma/Core/Types.h`)
- **DoD:** app boots to a loop, layers receive events/updates, asserts fire in Debug. ✅
- **Log:** _pre-existing (M0–M1)._

### 1.2 Math  ·  🟡 PARTIAL
`Math.h` (Vec3, Mat4, transforms, inverse, projections) plus new headers:
`Quat.h`, `Geometry.h`, `MathUtils.h`. All unit-tested.
- [x] Vec3, Mat4, Translate/Rotate/Scale, Radians, Inverse, LookAt, Perspective, Ortho
- [x] Quaternions: axis-angle, Hamilton product, rotate, `ToMat4`, normalize, **slerp**
- [x] Geometry: `Ray`, `AABB`, `Plane`, `Sphere`, `Frustum` + intersections
      (ray↔AABB/sphere/plane, AABB overlap, **frustum↔AABB culling**)
- [x] Utils: clamp, saturate, lerp (scalar+vec), min/max, length, distance, degrees
- [x] Added as headers-per-concern; `Tests/Math/MathTests.cpp` (13 cases)
- [ ] Vec2/Vec4 types; Mat3/normal matrix; T/R/S decompose; quaternion↔euler
- [ ] smoothstep, remap, random
- **DoD:** transforms, camera math, culling, and picking all pull from one math lib;
  tests cover matrix/quaternion identities and intersection edge cases. _(core ✅)_
- **Log:** _2026-08-11 — Quat + Geometry + MathUtils landed, 13 test cases green;
  unblocks camera (2.7), frustum culling, and ray picking._

### 1.3 Memory  ·  ✅ DONE
Allocation macros/wrappers with tag + site tracking, arena + pool allocators,
per-frame scratch, leak reporting on shutdown, peak/current counters.
- [x] `Allocator` interface + `SystemHeap`/`DebugHeap` (aligned_alloc)
- [x] `Arena` (linear, bump-pointer) with `Marker`/`RestoreTo` + `ArenaScope` RAII
- [x] `Pool` (fixed-size blocks, free-list)
- [x] `FrameScratch` per-frame 256 KB arena + `ResetFrameScratch()`
- [x] `TrackingAllocator` wraps any allocator: tag+site, current/peak counters,
      mutex-guarded; `ReportLeaks()` dumps outstanding sites sorted by size
- [x] `LUMA_NEW(tag, T)` / `LUMA_DELETE(tag, ptr)` / `LUMA_SCRATCH_NEW/DELETE`
      convenience macros (tag-aware, file/line stamped)
- [x] `Application::~Application()` calls `GlobalTracking().ReportLeaks()` on
      shutdown (Shipping: tracking is a no-op pass-through)
- [x] 17 memory test cases / 75+ assertions green (heap, arena, pool, scratch,
      tracking, leak report, thread-safety smoke test)
- **DoD:** per-frame scratch allocations cost ~0 and reset each frame; leaks
  surface at shutdown with tag + site. ✅
- **Log:** _2026-08-12 — Memory subsystem landed (Alloc.h/Arena.h/Pool.h/Track.h
  + 4 .cpp), 17 test cases green, leak report wired into Application dtor._

### 1.4 Logging  ·  ✅ DONE
`Luma/Core/Log.h` + console sink.
- [x] Severity levels (INFO/DEBUG/TRACE/WARNING/ERROR/FATAL)
- [x] Console output; categories/loggers
- [ ] File sink (rotating) writing to `Saved/Logs/`
- [ ] Structured fields (subsystem, resource) for the editor Console/Problems view
- **DoD:** logs reach console **and** file; editor Console can filter by severity/category.
- **Log:** _core done; file sink + structured fields pending._

### 1.5 File System  ·  🟡 PARTIAL  *(1.5a landed — sync path/well-known roots/watch; 1.5b = async I/O)*
A new `Engine/VFS/` module provides a virtual file system, well-known mount
points, and a poll-based file watcher. The runtime and editor now resolve all
asset/config paths through the VFS instead of doing ad-hoc directory walks.
- [x] `Luma::VFS::Path` — virtual address (`Engine:` / `Config:` / `Content:` /
      `Project:` / `Saved:` / `Intermediate:` / `Absolute`) with normalize
      (`.` / `..` / `\` → `/`, reject Windows-illegal chars)
- [x] `Luma::VFS::VFS` — Mount/Unmount/Resolve, Read/Write/Exists/IsFile/
      IsDirectory/CreateDirectories/Iterate; `VFS::Global()` singleton
      auto-bootstraps from a detected repo root
- [x] `Luma::VFS::FileWatcher` — poll-based, thread-safe, fires `Created` /
      `Modified` / `Removed`; first poll establishes baseline so existing
      files don't trigger spurious events
- [x] Well-known roots mounted by default: `Engine/`, `Config/`, `Content/`
      (siblings at repo root), plus `Saved/` + `Intermediate/`. Editor
      remounts Project/Saved/Intermediate under the active project when
      `--project <file.luma>` is passed
- [x] Runtime's "search upward for Engine.ini" hack replaced with
      `vfs.ReadText(Path(Config, "Engine.ini"))`. Editor's `FindEditorAsset`
      is now a 1-liner over VFS
- [x] 22 VFS test cases (PathTests / VFSTests / FileWatcherTests) — all green
- [ ] Async file I/O on the asset thread (1.5b — Phase 3/5 tie-in)
- [ ] `Config.cpp` / `Project.cpp` migrated to read through VFS (currently
      still use `std::ifstream` directly; not blocking, follow-up)
- **DoD:** all subsystems resolve paths through the VFS; a file-watch callback
  fires on change (drives hot reload). _(paths ✅, mounts ✅, watch ✅, async pending)_
- **Log:** _2026-08-13 — 1.5a landed (Engine/VFS module + tests). 22 test cases
  green; LumaEngine + LumaEditor build clean. Unblocks 2.3 (shader hot reload)
  and 5.4 (Content Browser). Async I/O + Config/Project migration deferred to 1.5b._

### 1.6 Platform  ·  ✅ DONE
GLFW window backend (hidden), Process, Cursor.
- [x] Window interface with GLFW backend behind it
- [x] Process spawn/util; cursor control
- [ ] Monitor/DPI enumeration surfaced to Slate (Phase 4 DPI tie-in)
- **DoD:** window create/resize/close, DPI scale query, subprocess launch all work. ✅ (DPI query pending)
- **Log:** _pre-existing (M1)._

### 1.7 Build System  ·  ✅ DONE
CMake ≥3.28, Ninja Multi-Config, 4 configs, presets, PowerShell scripts, Vulkan detect.
- [x] Debug / Development / Release / Shipping configs
- [x] `CMakePresets.json`, Configure/Build/Test/Run/Clean scripts
- [x] Vulkan SDK detection (`D:/VulkanSDK/...`), GLFW+Catch2+EnTT via FetchContent
- [ ] Shader compile step wired into the build (glslc → SPIR-V, cached) — see 2.3
- **DoD:** clean checkout configures + builds + tests + runs in all four configs.
- **Log:** _pre-existing (M0)._

### 1.8 Configuration  ·  🟡 PARTIAL
`Luma/Core/Config.h` + `Config/Engine.ini`.
- [x] INI-style engine config load
- [ ] Config **layering**: Engine → Project → Editor → User → Platform (override order)
- [ ] Write-back / save; typed getters with defaults; versioned config
- **DoD:** a project can override engine defaults; editor prefs persist to `Saved/`.
- **Log:** _engine config done; layering + save pending._

#### Project Settings system  ·  🟡 PARTIAL  *(AAA-style, extensible)*
Per-project settings as an extensible registry of pages (`SettingsPageRegistry`,
`ProjectSettingsStore`), each owning one section of a `Config/*.json` file; the
Project Settings window (Edit ▸ Project Settings) shows them grouped by category
in a left nav with editable fields on the right (Unreal-style). Plugin-extendable.
- [x] Backend-agnostic data models `Luma::ProjectSettings` (`Engine/ProjectSettings`):
      General, Physics, Audio, Time, Tags & Layers, Navigation, Input, Packaging —
      each tolerant `Save/Load/Sanitize` to a `Config/*.json` section, runtime-readable
- [x] Editor pages (`Editor/panels/ProjectSettings`) for every category above, plus the
      existing Display/Rendering (`Graphics::GraphicsSettings`), Simulation, Maps & Modes;
      shared `RowLayout` styling, tooltips, dynamic-height list editors (buses, tags,
      32 layer slots, action/axis bindings, included scenes)
- [x] Graphics (Display/Rendering) apply **live** (renderer reads the settings each frame)
- [ ] Physics → copy into `PhysicsSettingsGlobal()` at play start (waits on Engine/CRXSH
      on main; data model mirrors it, seam marked in `EditorScreen::BeginPlay`)
- [ ] Packaging → cook reads `Config/Packaging.json` (waits on Engine/Packaging on main;
      JSON key contract agreed with the packaging work)
- [ ] Input → bind tokens to a runtime `Luma::Input::ActionMap` (waits on the input module)
- [ ] Audio → consumed by a mixer when one exists (persisted today)
- **DoD:** every category persists to the project's `Config/` and reloads on open; graphics
      applies live; others persist with a defined consumer contract. _(persistence ✅,
      graphics-live ✅, remaining runtime handoffs gated on sibling modules)_
- **Log:** _2026-12-06 — Project Settings data models + editor pages landed on
      `claude/project-settings-6da75a`; `LumaProjectSettings` lib + 24 settings test cases
      (165 assertions) green, editor builds. Physics/Packaging field+JSON contracts
      coordinated with the CRXSH and packaging sessions._

### 1.9 Serialization  ·  🟡 PARTIAL  *(foundational — unblocks Scene/Asset save)*
`Luma::Serialization` module now exists (`Engine/Serialization`): `SerialValue`
value tree + JSON reader/writer + a reflection/property registry. Fully TDD'd.
- [x] `SerialValue` ordered value tree (null/bool/int/float/string/array/object)
- [x] JSON text archive: `WriteJson` (deterministic, pretty/compact) + `ParseJson`
      (comments, escapes, error line:col) — round-trips
- [x] Reflection/property registry (`Reflection.h`): `TypeBuilder`/`TypeInfo`,
      per-property metadata (category, tooltip, range, read-only), `SerialTraits`
      customization point — shared with 3.2 and the future Inspector (5.3)
- [x] Serialize primitives, enums, std::string, math `Vec3`, and reflected structs
      (`SerializeObject`/`DeserializeObject`); missing members keep defaults
      (forward/backward compatible — proven by test)
- [ ] Binary archive (compact runtime format) alongside JSON
- [ ] Explicit document versioning + upgraders
- [ ] Object references / IDs (foundation for asset GUIDs, 5.6)
- **DoD:** a component struct round-trips text↔binary; adding a field with a default
  loads old files without breaking. _(text ✅ + forward-compat ✅; binary pending)_
- **Log:** _2026-08-11 — SerialValue+JSON+Reflection modules landed, 24 test cases /
  ~108 assertions green; float output uses full f32 round-trip precision (cosmetic
  shortening TODO)._

---
---

# PHASE 2 — RENDERER  ·  🟡 PARTIAL (advanced)

**Goal:** a modern Vulkan renderer behind the RHI that draws PBR meshes, materials,
textures, lights, and shadows, and is structured so post-processing and advanced
features slot in without a rewrite. Substantially built already.

**Depends on:** Phase 1 (Core, Math, Platform).
**Definition of phase done:** meshes with material instances + textures render under
multiple lights with shadows; camera system supports editor + runtime cameras; resize/
vsync/validation clean; a post-process hook point exists.

### 2.1 Vulkan Foundation  ·  ✅ DONE
Instance/validation → device select → queues → surface → swapchain → command pools/
buffers → sync (semaphores/fences) → memory allocator → per-frame management → resize.
- [x] Instance + validation layers (clean), physical/logical device, queues
- [x] Swapchain create/recreate on resize; frames-in-flight
- [x] Command pools/buffers, semaphores, fences
- [x] GPU memory allocator (`VulkanMemory`)
- [x] Dynamic rendering / render pass path; MSAA (4x) on the scene target
- **DoD:** clear+present validation-clean, survives resize/minimize, clean shutdown. ✅
- **Log:** _pre-existing (M2 + later)._

### 2.2 GPU Resources  ·  ✅ DONE
Buffers, images, textures, staging/upload.
- [x] Vertex/index/uniform buffers; staged uploads
- [x] `VulkanTexture` (images, views, samplers)
- [ ] Bindless / descriptor-indexing path (future scale) — architecture note only
- **DoD:** create/update/destroy buffers & textures with correct lifetime; no leaks.
- **Log:** _pre-existing._

### 2.3 Shaders  ·  🟡 PARTIAL
`VulkanShader`; GLSL sources under `Vulkan/shaders/` (scene.vert/frag, grid, sky…).
- [x] Load SPIR-V, create shader modules, build pipelines
- [ ] **Build-time shader compilation** (glslc → SPIR-V) wired into CMake, cached
- [ ] Shader reflection (descriptor layouts auto-derived)
- [ ] Compile errors surfaced to the editor Console/Problems (5.5 tie-in)
- [ ] Hot-reload shaders on file change (1.5 file-watch tie-in)
- **DoD:** editing a `.frag` and saving recompiles + reloads live with errors reported
  in-editor; no manual SPIR-V steps.
- **Log:** _pipeline creation done; compile pipeline + reflection + hot-reload pending._

### 2.4 Materials  ·  ✅ DONE (Phase 1)  *(graph authoring = 5.10, Phase 2)*
Unreal-style PBR materials as assets (spec/plan:
`docs/superpowers/{specs,plans}/2026-11-20-pbr-material-system*`).
- [x] PBR shading (metallic/roughness/specular, F0 = 0.08 × Specular) + sky IBL
- [x] **Assets** — Material (`.lmat` v3) and Material Instance (`.lmatinst`,
      per-parameter overrides, parent chains, cycle-safe) referenced by
      Unreal-style virtual paths (`/Game/...`, `/Engine/...`); engine
      Default Material; `MaterialLibrary` resolve/edit/save/revert/hot-reload
- [x] **Inputs** — Base Color, Metallic, Specular, Roughness, Normal (OpenGL,
      flip green, strength), Emissive (HDR), AO, Opacity Mask; each a constant
      or a texture (channel select, tint/scale, tiling/offset)
- [x] **Textures** — color space as a flag (sRGB/linear by name), bindless
      cache with full mip chains and per-texture sRGB/linear views
- [x] **Renderer** — `material_common.glsl` (`EvaluateMaterial`, the Phase-2
      graph insertion point), material table SSBO, per-section draws,
      Opaque/Masked × one/two-sided permutations, emissive G-buffer target,
      Unlit shading model, masked shadows
- [x] **Scenes** — per-section material slots on Mesh Renderer; legacy inline
      colors migrate to Material Instances
- [x] **Editor** — Material Editor tab (details + live preview), Inspector
      slots, Content Browser create/from-textures/drag-and-drop, GPU thumbnails
- **DoD:** ✅ materials are assets referenced by meshes; instances override
  params; textures bind through the material.
- **Log:** _2026-11-20 — Phase 1 complete on `feature/pbr-material-system`
  (Tasks 0–19). Node-graph authoring is Phase 2 (5.10)._

### 2.5 Meshes  ·  🟡 PARTIAL
`Engine/Rendering/Mesh` — built-in primitives (cube/sphere/plane…) + PBR draw.
- [x] Primitive mesh generation + GPU buffers + draw path
- [x] Imported static meshes (from glTF/OBJ/FBX via asset pipeline 5.6), placed and assigned
      in the editor (T-0004)
- [ ] Skeletal mesh support (skinning) — architecture for Animation (3.7)
- [ ] Instancing + LOD hooks; mesh streaming architecture
- **DoD:** an imported mesh asset renders identically to a primitive; instanced draw
  path exists for repeated meshes.
- **Log:** _primitives done; imported/skeletal/instancing pending._

### 2.6 Textures  ·  ✅ DONE (core)
- [x] Upload, sampling, mipmaps, sRGB/linear handling in shaders
- [ ] Compressed formats (BCn) + import-time processing (5.5 tie-in)
- **DoD:** textures render correct color space; large textures don't stall the frame.
- **Log:** _core done; compression pending._

### 2.7 Camera  ·  🟡 PARTIAL
Editor fly/orbit camera lives in `VulkanSceneView`; now also a real `CameraComponent`.
- [x] Editor camera (perspective, orbit/fly, focus) driving the scene view
- [x] `CameraComponent` (perspective/ortho, FOV, near/far, `primary`) as a real ECS
      component with `ProjectionMatrix(aspect)`; reflected + scene-serialized
- [ ] Renderer/editor consume the primary CameraComponent (play uses game camera,
      edit uses the editor camera)
- [ ] Ortho + top/front/side views; view switching (5.1 viewport tie-in)
- **DoD:** cameras are components in the scene; play mode uses the game camera, edit
  mode uses the editor camera; ortho/persp switch works. _(component ✅; wiring pending)_
- **Log:** _2026-08-11 — CameraComponent + projection math landed, 3 test cases green;
  renderer/editor wiring still pending (needs play mode 5.8)._

### 2.8 Lighting  ·  ✅ DONE (core)
Multi-light PBR + analytic sky; directional sun shadow mapping (PCF).
- [x] Directional / point / spot lights (multi-light)
- [x] Analytic Preetham sky via `EnvironmentComponent`; sky IBL
- [x] Directional (sun) shadow map with PCF
- [ ] Point/spot shadows; cascaded shadow maps for large scenes
- [ ] Architecture stubs for future GI (documented, not implemented)
- **DoD:** many lights render correctly; sun casts soft shadows; adding point-light
  shadows doesn't require a renderer rewrite.
- **Log:** _lights + sun shadow done; point/spot + cascades pending._

### 2.9 Post-Processing (architecture)  ·  🔲 TODO
- [ ] HDR render target + tone mapping (ACES/Reinhard)
- [ ] Post chain hook point (bloom, color grading, SSAO, AA/TAA) — build the *pipeline*,
      add effects incrementally
- **DoD:** a tone-mapping pass runs on an HDR target; new effects register into the
  chain without touching core render loop.
- **Log:** _(pending)_

---
---

# PHASE 3 — RUNTIME  ·  🟡 PARTIAL

**Goal:** the gameplay substrate — scenes, entities/components, input, physics, audio,
animation — all serializable and editor-integrated, with runtime state isolated from
authoring state.

**Depends on:** Phase 1 (serialization 1.9), Phase 2 (renderer for mesh/camera/light).
**Definition of phase done:** a scene of entities with components saves/loads, plays
(physics + input + audio + animation tick) without mutating the authoring scene, and
stops back to the authored state.

### 3.1 Scene  ·  🟡 PARTIAL
`Engine/Scene` — EnTT-backed world + registry; editor drives outliner/inspector/gizmo from it.
- [x] World/registry, entity create/destroy, iterate
- [x] Editor reads/writes the scene (outliner, inspector, gizmo, viewport)
- [x] Scene **serialization** (`SceneSerializer` → JSON, save/load string + file) —
      round-trips all built-in components; clears target on load; error reporting
- [ ] Transform **hierarchy** (parent/child, world vs local transforms)
- [ ] Wire save/load into the editor + project (`.lscene` files under Content/Scenes)
- [ ] Scene duplication, instancing, **prefabs**
- [ ] Runtime-state isolation (play copies the scene; stop restores)
- **DoD:** hierarchy reparenting works in the outliner; a scene round-trips to disk;
  entering/exiting play doesn't corrupt the authored scene. _(round-trip ✅)_
- **Log:** _2026-08-11 — SceneSerializer landed (reflection-driven), 4 test cases green;
  hierarchy/editor-wiring/prefabs/play-isolation still pending._

### 3.2 Entities & Components  ·  🟡 PARTIAL
Components: Name, Transform, MeshRenderer, Light, Environment.
- [x] Core components above, integrated with rendering
- [x] Reflected properties for all 5 built-in components (`ComponentReflection`) —
      drives serialization (1.9) and is ready for the Inspector (5.3)
- [ ] `CameraComponent` (2.7), `Collider`/`RigidBody` (3.5), `AudioSource` (3.6),
      `Animator` (3.7), `ScriptComponent`, `Navigation` — reflect each as added
- **DoD:** each component is reflected → auto-serializes and auto-appears in the Inspector.
  _(reflection + auto-serialize ✅ for current components; Inspector wiring is 5.3)_
- **Log:** _2026-08-11 — Name/Transform/MeshRenderer/Light/Environment reflected._

### 3.3 Input  ·  🟡 PARTIAL  *(full module in code 2026-12; Play-mode dispatch unverified)*
Event-based input plus a full `Engine/Input` module (Unreal "Enhanced Input" style).
- [x] Raw keyboard/mouse events through the platform/event system
- [x] Input **abstraction**: Actions, Axes, Bindings, Composites, Interactions, Processors,
      Control Schemes, Context stack, rebinding/overrides, conflict detection — authored as
      `InputActionAsset`s and serialized
- [x] Gamepad/controller support (`Devices/GamepadDevice` + `DeviceManager`, `VirtualDevice`)
- [ ] Play dispatch through `InputInstance`/`PlayerManager` wired into editor PIE (today PIE
      reads raw keyboard/mouse; the runtime instance pipeline isn't driven on Play)
- [ ] Templates consume the input system (not ad-hoc key checks)
- **DoD:** a rebindable "Jump"/"MoveForward" action fires from key or pad; edit vs play
  input contexts don't collide. _(module ✅; Play wiring pending)_
- **Log:** _2026-12-07 — `Engine/Input` module audited present (actions/bindings/devices/
  rebinding/runtime); `InputInstance` not yet referenced from `EditorScreen`._

### 3.4 Physics (CRXSH engine)  ·  🟡 PARTIAL  *(rigid-body core + ECS integration)*
- [x] `Engine/CRXSH` — custom rigid-body engine (`Luma::CRXSH`), engine-agnostic
      core (depends only on `Luma::Math`): static/dynamic/kinematic bodies,
      box/sphere/capsule/convex colliders, sort-and-sweep broadphase, analytic +
      GJK/EPA narrowphase, sequential-impulse contact solver (friction,
      restitution, Baumgarte, warm starting), gravity, sleeping, DOF constraints.
- [x] `RigidBodyComponent` + `ColliderComponent` (reflected, serialized,
      Inspector, registered under "Physics").
- [x] Physics scene system (`ISceneSystem::FixedUpdate`), isolated per play
      session, steps the world and writes poses back to `Transform`. Bound to a
      `Luma::PhysicsSettings` config (gravity/iterations/sleeping).
- [x] Tests under `Tests/CRXSH` for collision, GJK/EPA, inertia and the solver
      (falling box rests on static ground; restitution bounce).
- [x] Raycasts + overlap queries (`Queries/Raycast`), trigger + collision events
      (`Collision/CollisionEvents`, `Engine/PhysicsEvents`), constraints/**joints**
      (`Dynamics/Joints`), kinematic **character controller** (`Gameplay/CharacterController`),
      **raycast vehicle** (`Vehicles/RaycastVehicle`).
- [x] Physics **debug draw** in the viewport (`integration/PhysicsDebugDraw`).
- [x] **Heightfield / Terrain Collider** (`c8db8804`) — heightfield shape + Terrain Collider
      component auto-added to new and loaded landscapes.
- [ ] Convex hulls derived from arbitrary mesh assets (static-mesh colliders).
- **DoD (met for core):** a dynamic body falls onto static geometry and rests,
  observable in the editor viewport on Play.
- **Log:** CRXSH rigid-body engine + ECS physics integration landed (box/sphere/
  capsule/convex, SI solver, per-session worlds). _2026-12-07 — audited: queries,
  trigger/collision events, joints, character controller, raycast vehicle, debug draw and a
  heightfield Terrain Collider all present; mesh-derived convex hulls still pending._

### 3.5 Audio  ·  🟡 PARTIAL  *(decode + editor preview only)*
- [x] `Engine/Audio` (`Luma::Audio`, miniaudio): WAV/MP3 decode, waveform peaks, one-shot
      editor preview (`AudioPreview`)
- [ ] Audio subsystem + backend; 2D and 3D positional audio
- [ ] Audio assets, sources, buses, volume, spatialization, doppler, reverb (arch)
- [ ] `AudioSource` / `AudioListener` components
- **DoD:** a positioned sound attenuates/pans with the listener; a music bus controls volume.
- **Log:** _(pending)_

### 3.6 Animation  ·  🟡 PARTIAL  *(implemented in code 2026-12; renderer-skinning/packaged parity unverified)*
Lives in `Engine/Scene` (Animation*) + `Engine/Rig` + CRXSH `AnimatedCharacter`.
- [x] Skeletal animation runtime (`AnimationSystem`, `AnimationInstance`, pose blending)
- [x] Animation clips, graphs, state machines, blend trees (`AnimationGraph`,
      `AnimationBlueprintDocument`/`Compiler`, `AnimationStateMachine*`, `AnimationPoseBlending`)
- [x] Retargeting (`Engine/Rig`: `RigCore`, `BoneMapping`, `Retarget`, `Migration`)
- [ ] Skinning path in the renderer (2.5) verified end-to-end; animation-event dispatch
- [ ] `Animator`/animation component surfaced + Inspector/editor parity confirmed
- **DoD:** a skeletal mesh plays a clip; a 2-state machine blends on a parameter.
- **Log:** _2026-12-07 — animation runtime + rig/retarget + anim-blueprint graph audited
  present in code; GPU skinning + event dispatch + packaged parity unverified (no runtime run)._
  _2026-12-08 — **packaged/standalone parity VERIFIED**: new engine `AnimationBlueprintSystem`
  (`ISceneSystem`) drives the ABP during Play in the **standalone** `Runtime/Sandbox`
  build — an authored Idle/Walk/Run state machine compiles, retargets Mixamo clips
  through the `.lrig`, and poses the character (no T-pose) in `LumaEngine.exe`. See
  `Task-Dos/THIRD_PERSON_PLAYABLE_LEVEL.md` §7. Event dispatch still unverified._

---
---

# PHASE 4 — SLATE (Custom UI Framework)  ·  🟡 PARTIAL

**Goal:** elevate Luma Slate from functional to a professional, reusable design system
— sharp Inter typography, DPI-correct, token-driven widgets, docking, theme — used by
the Project Browser, Editor, and every future tool.

**Depends on:** Phase 1 (platform/DPI), Phase 2 (renders through a Vulkan UI pass — exists).
**Definition of phase done:** a documented widget set + design tokens render crisply at
any DPI in a consistent theme; all editor/project-browser UI is built from them.

### 4.1 Slate Core  ·  🟡 PARTIAL
`Context`, `DrawList`, `Types`, immediate-mode-style pipeline; Vulkan UI pass exists.
- [x] Context + draw list + Vulkan UI pass rendering
- [x] Event/input routing into widgets
- [ ] Retained layout/interaction state hardening; perf (don't rebuild UI needlessly)
- **DoD:** UI renders through the RHI, handles input, and stays responsive with many widgets.
- **Log:** _core pipeline done; perf/retained-state hardening pending._

### 4.2 Rendering  ·  🟡 PARTIAL
- [x] Draw list → Vulkan UI pass (batched quads/text/images)
- [ ] Anti-aliased primitives, rounded rects, clipping stack polish
- **DoD:** crisp edges, correct clipping in nested/scrolled panels.
- **Log:** _(partial)_

### 4.3 Text  ·  🟡 PARTIAL
`Font.h`/`Font.cpp`, `Image` glyph atlas.
- [x] Font atlas + text rendering in the draw list
- [x] UTF-8 text with a Latin-1 glyph range (unit symbols such as `°`); atlas grows to fit
- [ ] Sub-pixel/hinted crisp rendering; per-DPI atlas regeneration
- [ ] Text layout: wrapping, alignment, ellipsis, mixed weights
- **DoD:** text is sharp at 100–200% DPI; long labels ellipsize; multi-weight runs lay out.
- **Log:** _(partial)_

### 4.4 Inter (typography)  ·  🟡 PARTIAL  *(active: `Inter/` just added)*
- [x] Inter font files present in repo (`Inter/`)
- [ ] Load Inter Regular/Medium/SemiBold/Bold into the Slate font system
- [ ] Replace the current UI font everywhere (editor + project browser) with Inter
- [ ] Monospace font wired for Console/logs/code
- [ ] Typography scale/tokens (sizes, weights, line-height) in the theme (4.7)
- **DoD:** every piece of UI text renders in the correct Inter weight; console uses mono.
- **Log:** _Inter files added; loading + rollout pending._

### 4.5 Widgets  ·  🟡 PARTIAL
Have: panels, tabs, dock headers, colored X/Y/Z drag fields, menu bar, cursors.
Target reusable set: `LumaButton, LumaIconButton, LumaInput, LumaDropdown, LumaCheckbox,
LumaToggle, LumaSlider, LumaTab, LumaPanel, LumaTree, LumaProperty, LumaSearchBox,
LumaMenu, LumaContextMenu, LumaTooltip, LumaDialog, LumaProgressBar`.
- [x] Panels, tabs, drag-number fields, menu bar
- [x] **Input widgets (Unreal-grade, 2026-11-20):** shared `TextEditState` core (selection,
      word motion, Ctrl+A/C/X/V/Z/Y, undo, Escape revert, UTF-8 carets, scroll-to-caret);
      `EditableText` with commit reasons (Enter / focus lost / cleared); `SpinBox` /
      `SpinBoxInt` (click to type math expressions, drag to scrub with Shift/Ctrl, pointer
      lock, limits, snapping, slider fill, units, drag begin/end events for undo);
      `VectorField` (2-4); tri-state `Checkbox` with a tick glyph; Tab / Shift+Tab focus
      chain; system clipboard through `Context::SetClipboardHandlers`. Existing
      `TextField` / `SearchBox` / `DragFloat` / `Vector3Field` route through them.
- [ ] Fill out the full widget catalog above with consistent states
      (hover/active/focus/disabled/selected)
- [ ] Tree, property row, search box, dialog, tooltip, context menu, progress bar
- **DoD:** every listed widget exists, is token-styled, and has all interaction states.
- **Log:** _(partial)_

### 4.6 Layout  ·  🟡 PARTIAL
- [x] Panel layout + splitters
- [ ] Flex/stack/grid layout primitives; spacing/padding tokens; alignment
- **DoD:** panels compose via layout primitives; spacing comes from tokens, not literals.
- **Log:** _(partial)_

### 4.7 Docking  ·  ✅ DONE (core)
`DockSpace` — dockable panels, tabs, drag-to-dock, dock compass, edge pods.
- [x] Dock/undock, tabbing, drag-to-dock with compass indicator, edge dock pods
- [ ] Float windows; save/restore layouts to `Saved/`
- **DoD:** user arranges panels and the layout persists across restarts.
- **Log:** _docking core done; float + layout persistence pending._

### 4.8 Theme (design tokens)  ·  🟡 PARTIAL
Rich theme + SemiBold UI font already in place.
- [x] Base dark theme, accent, panel surfaces
- [ ] Centralized **design tokens**: colors, typography, spacing, sizing, borders,
      radius, shadows, elevation, icons, animation, interaction states — consumed by
      every widget
- [ ] Light/high-contrast variants (accessibility 4.10 tie-in)
- **DoD:** changing a token restyles the whole product consistently; no hard-coded colors.
- **Log:** _theme exists; token system consolidation pending._

### 4.9 Icons  ·  🔲 TODO
- [ ] Consistent crisp icon set (entity types, toolbar, file types) + atlas
- [ ] DPI-correct icon rendering
- **DoD:** all toolbars/outliner/content-browser use one coherent icon set.
- **Log:** _(pending)_

### 4.10 Accessibility (foundation)  ·  🔲 TODO
- [ ] Keyboard navigation + focus management; tooltips
- [ ] Font scaling; color-independent status indicators; high-contrast theme
- **DoD:** the editor is navigable by keyboard; status isn't conveyed by color alone.
- **Log:** _(pending)_

### 4.11 Screen-space Canvas / HUD UI  ·  🟡 PARTIAL  *(new 2026-12; runtime-rendered)*
A game-facing UI layer separate from editor Slate: `Engine/UI/Runtime`
(`CanvasAsset` `.lcanvas`, `CanvasInstance`, `CanvasRenderer`, `CanvasScreenSpace`,
`CanvasService`) + `Engine/UI/Scene` (`CanvasComponent`, `CanvasSceneSystem`).
- [x] `.lcanvas` asset + serializer; CanvasComponent instantiated on play by the scene system
- [x] Screen-space render path with runtime font/texture resolution; drawn by the editor
      game view **and the standalone runtime** (`Runtime/Sandbox/main.cpp`)
- [x] Text effects: outline, drop shadow, background fill (authored in the canvas inspector)
- [ ] World-space canvases; full widget parity with Slate; layout anchoring polish
- **DoD:** a HUD authored as a `.lcanvas` renders over gameplay in both the editor and a
  packaged build. _(screen-space ✅ in code; world-space + parity pending.)_
- **Log:** _2026-12-07 — audited present; screen-space HUD is the one thing the standalone
  runtime currently renders (world/3D rendering still absent)._

---
---

# PHASE 5 — EDITOR  ·  🟡 PARTIAL

**Goal:** a professional, dockable editor workspace built entirely on Slate — viewport,
outliner, inspector, content browser, console, profiler, transform tools, play/stop.

**Depends on:** Phases 2–4. **Definition of phase done:** author a scene end-to-end
(place/transform entities, edit properties, browse content, read console, play/stop).

### 5.1 Viewport  ·  🟡 PARTIAL
Scene view renders through Vulkan; editor camera; grid; MSAA.
- [x] 3D viewport with editor camera, grid, sky, lit meshes
- [ ] View modes (persp/ortho, top/front/side), focus-selected, snapping, gizmo overlay
- [ ] Viewport toolbar (camera speed, view mode, gizmo mode, snap settings)
- **DoD:** artists frame/focus, switch views, and snap while placing objects.
- **Log:** _rendering + camera done; view modes/toolbar/snapping pending._

### 5.2 World Outliner  ·  🟡 PARTIAL
Driven from the ECS.
- [x] Lists scene entities; selection drives inspector/gizmo
- [ ] Search, multi-select, rename, delete, duplicate, parent/unparent (needs 3.1 hierarchy),
      visibility, lock, context menu, entity type icons
- **DoD:** full hierarchy management from the outliner with a right-click menu.
- **Log:** _list + selection done; the rest pending._

### 5.3 Inspector  ·  🟡 PARTIAL
Shows selected entity's components; colored X/Y/Z transform fields.
- [x] Displays components of the selected entity; editable transform
- [ ] **Reflection-driven** property UI (auto-build from 1.9/3.2 metadata: ranges,
      categories, read-only, tooltips) — no hard-coded panels
- [ ] Add/remove component UI; multi-edit
- **DoD:** adding a reflected field to any component makes it appear+edit in the Inspector
  with no Inspector code changes.
- [x] Numeric rows use `SpinBox` with limits, units and slider fills; Unreal-style material
      slots (thumbnail, searchable combo, Use Selected / Browse / Reset, double-click opens)
- **Log:** _transform editing done; spin boxes + material slots 2026-11-20; reflection-driven UI pending (needs 1.9)._

### 5.4 Content Browser  ·  🟡 PARTIAL  *(implemented in code; see 5.6 import pipeline)*
- [ ] Folder tree + asset grid/list; thumbnails; search/filter/sort
- [ ] Drag-and-drop into scene/inspector; import; rename/delete/duplicate; asset preview
- [ ] Backed by the Asset Registry (5.6)
- **DoD:** browse project assets, drag a mesh into the viewport, import a new file.
- **Log:** _(pending)_

### 5.5 Console  ·  🟡 PARTIAL
Editor references a console; core Log exists.
- [x] Console surface in the editor
- [ ] Filter by severity/category; search; clickable errors (jump to source/shader)
- [ ] **Problems** view for compile/shader/import errors (2.3/5.6 tie-in)
- **DoD:** logs stream in with filtering; a shader compile error is clickable.
- **Log:** _(partial)_

### 5.6 Asset Tools — Pipeline + Registry  ·  🟡 PARTIAL  *(import landed: T-0003)*
`Engine/AssetImport` (`Luma::AssetImport`) — Interchange-style: **translators** (source →
`ImportScene`), **pipelines** (settings → `ImportPlan` of asset requests), **factories**
(requests → `.lmesh` / `.lmat` / textures / sounds + `.meta`), and an async `ImportSession`.
- [x] Formats: glTF, GLB, FBX, OBJ (Assimp) · PNG, JPEG, TGA, BMP, PSD, HDR, EXR · WAV, MP3
- [x] **Import window** (`Editor/panels/ImportDialog`): per-file tree with checkboxes,
      Common/Meshes/Materials/Textures/Audio settings, presets + last-used settings,
      conflict policy (Overwrite / Skip / Keep Both); opened from the Content Browser
      Import button, Assets → Import..., and drag & drop from Explorer (folders recurse)
- [x] `.meta` sidecar per asset: GUID, source path/size/mtime/hash, importer, settings
- [x] **Reimport** (context menu) with the recorded settings; "source changed" badge from a
      cached `SourceWatch` (checked on the Job System — never per frame)
- [x] Async: reading the source and writing assets run off the main thread with
      Background Tasks entries; a model is parsed once per run (`ModelPayloadCache`)
- [x] Thumbnails: 3D mesh/material previews, images (incl. PSD/HDR/EXR), sound waveforms;
      produced within a frame budget; sound tiles have a play button (`Luma::Audio`)
- [x] Missing referenced textures are warnings (material created without them)
- [ ] Skeletal meshes / animation, LODs, collision, BCn compression, HDR/EXR as material
      textures (lead), fonts/shaders import, hot reload
- [x] **Static meshes in the level (T-0004):** drag a mesh from the Content Browser into the
      viewport (placement preview resting on the surface under the cursor, grid snapping);
      Inspector **Static Mesh** row (searchable picker, Use Selected / Browse / Reset, drop
      target); material slots follow the mesh (slot names, the mesh's own materials as
      defaults); actors save their mesh by virtual path; renames move `.meta` and retarget
      the open scene
- [ ] Redirectors for scenes that are not open when an asset is renamed; Static Mesh
      Editor; "Replace Selected Actors with"; multi-asset drops (multi-select)
- **DoD:** dropping a glTF into the project imports it, registers a GUID, and it renders
  from the Content Browser; re-importing updates it live.
- **Log:** _import pipeline, window, reimport, thumbnails and sound preview done (T-0003);
  static mesh placement/assignment done (T-0004); the items above pending._

### 5.7 Transform Tools & Gizmos  ·  🟡 PARTIAL
`Editor/Gizmo` — translate gizmo only.
- [x] Translate gizmo
- [ ] Rotate + scale gizmos; world/local space; axis constraints
- [ ] Grid/rotation/scale snapping
- **DoD:** move/rotate/scale with axis locks and snapping in world or local space.
- **Log:** _translate done; rotate/scale/snapping pending._

### 5.8 Play / Simulation System  ·  🟡 PARTIAL  *(SceneRunner play/pause/stop/step + scene isolation in code)*
- [x] Edit / Play modes with Play/Pause/Stop/Step via `SceneRunner` (begin/tick/pause/step)
- [x] Runtime state isolated from the authoring scene (play copies the scene; stop restores)
- [ ] Standalone runtime parity — the editor plays through scene systems, but
      `Runtime/Sandbox` composites only the screen-space HUD, not world geometry (8.1)
- [ ] Full input dispatch in Play through `InputInstance` (3.3), not raw keys
- **DoD:** press Play → game ticks (physics/input/anim); Stop → authored scene restored.
  _(editor Play ✅; standalone world render + full input dispatch pending)_
- **Log:** _2026-12-07 — `SceneRunner` begin/tick/pause/step with authoring-scene isolation
  audited present; it also drives the standalone runtime (HUD-only render)._

### 5.9 Editor Workspace / Layouts  ·  🟡 PARTIAL
Dockable panels + branded menu bar exist.
- [x] Dockable panels, branded menu bar (logo/wordmark), project pill
- [ ] Save/restore named layouts; reset-to-default; per-project layout in `Saved/`
- **DoD:** users rearrange docks and restore layouts across sessions.
- **Log:** _docking + menu bar done; layout persistence pending._

### 5.10 Material Editor  ·  🟡 PARTIAL  *(Phase 1 done; node graph = Phase 2)*
Phase 1 (done): `Editor/panels/MaterialEditor` — one dock tab per Material /
Material Instance, opened by Content Browser double-click: toolbar (Save,
Browse, preview shape, sky), orbitable live preview, Details for settings and
every input, instance Parent picker + per-row overrides, `*` dirty marker,
Save / Don't Save / Cancel on close. Edits are live in every viewport.
Phase 2 (next): the Unreal-style **node graph** — graph canvas centre,
details/properties + preview, compiled into `EvaluateMaterial`.
- [x] Panel shell, opened from the Content Browser, one tab per asset
- [x] Details pane (settings + inputs) and live preview
- [x] Dirty tracking + save (Ctrl+S / close prompt)
- [ ] Node canvas — nodes, drag-move, select, pan/zoom
- [ ] Searchable node palette (right-click canvas) → add node at cursor
- [ ] Pin wiring — drag wire, type-checked connects, Bézier links
- [x] Graph → GLSL compiler (`Luma::MaterialCompiler`): typed chunks, constant
      folding, CPU preshaders for uniform expressions, static-switch permutations,
      functions + parameter collections, per-pass GLSL from templates; graph in
      `.lmat` v4 (v3 migrates on load). Runtime GLSL → SPIR-V via
      `Luma::ShaderCompiler` (shaderc, async, disk cache). Rendered through
      per-material pipelines in G-buffer, shadows, selection, forward
      translucency (refraction) and post-process; shading models DefaultLit,
      Unlit, Subsurface, Clear Coat, Two-Sided Foliage. Editor bridge compiles in
      the background, keeps the last good shaders on error, instance edits are
      parameter-only. _(2026-11-22, plan `2026-11-20-material-graph-compiler`)_
- [ ] Parameters/settings/errors panel + Content Browser create menus for
      Material Functions / Parameter Collections (waiting on in-flight UI work)
- [ ] Node graph editor (Unreal-style: generic `Editor/GraphEditor` module +
      Material Editor + Material Instance Editor) — next project
- **DoD:** edit a material graph in the dock, see live preview, save/reload `.lmat`
  without leaving the editor.
- **Log:** _2026-11-20 — Phase 1 (instance-style editor) shipped with the PBR
  material system; node graph is the next project._
  _2026-11-22 — material graph compiler + compiled-material renderer landed
  (graph materials render everywhere; Phase-1 showcase previews match their
  goldens). Open: decals, UI, light functions, volumes, cloth/hair/eye
  shading; the visual graph editor (next)._

### 5.11 ProMesh — In-Editor Modeling  ·  🟡 PARTIAL  *(new 2026-12)*
`Engine/ProMesh` (`EditableMesh`, `Operations`, `Primitives`, `Picking`, `RenderMesh`)
+ an Unreal Modeling-Mode-style panel (`Editor/panels/ProMesh`, `ProMeshWindow`).
- [x] Editable mesh with Object/Vertex/Edge/Face selection modes and picking
- [x] Tool categories (Create / XForm / Model / Mesh / Normals / UVs / Materials / Details);
      operations such as Extrude / Inset / Duplicate / Delete, applied with one undo step
- [x] In-viewport primitive placement (Create grid); standalone ProMesh workspace window
- [ ] Full tool parity (bevel/boolean/weld/retopo), UV/material editing depth, asset export
      path (editable mesh → `.lmesh` asset) verified end-to-end
- **DoD:** model/edit a mesh in the editor, commit it to a `.lmesh` asset, and place it.
- **Log:** _2026-12-07 — ProMesh module + Modeling-Mode panel + standalone window audited
  present (Stage 1 + Create grid + in-viewport placement); deeper tools/export pending._

---
---

# PHASE 6 — PROJECT BROWSER  ·  🟡 PARTIAL

**Goal:** a first-class, polished launcher — manage, create, and open projects — sharing
the exact Slate design system with the editor so they feel like one product.

**Depends on:** Phase 4 (Slate/Inter/tokens), Phase 1 (config/serialization for `.luma`).
**Definition of phase done:** create a project from a template, it opens in the editor,
and it reappears in a styled recent-projects list.

### 6.1 Projects (list/manage)  ·  🟡 PARTIAL
`Editor/ProjectBrowser` — list + creation exist.
- [x] Project list + creation flow
- [ ] Rich entries: name, path, thumbnail, last-opened, engine version
- [ ] Search, sort, remove-from-list, reveal in Explorer, project info
- **DoD:** recent projects show thumbnails/metadata and open on click.
- **Log:** _(partial)_

### 6.2 Templates (data-driven)  ·  🟡 PARTIAL
Have 4 thumbnails (`Templates/*.png`); no data-driven template packages yet.
- [x] Template thumbnails (Empty/First Person/Third Person/Top Down)
- [ ] **Template = full init package** (scene, camera, input bindings, controller,
      config), not just a thumbnail — data-driven so new templates need no browser rewrite
- [ ] Empty / FP / TP / TopDown packages; architecture for Vehicle/2D/VR/etc.
- **DoD:** picking "First Person" scaffolds a runnable FP project (controller+camera+input).
- **Log:** _thumbnails done; template packages pending._

### 6.3 Creation Workflow  ·  🟡 PARTIAL
- [x] Basic create flow
- [ ] Professional New-Project UI: name, location, template, render config, target
      platform, project settings — Slate/Inter styled
- **DoD:** the New-Project screen matches editor styling and collects real settings.
- **Log:** _(partial)_

### 6.4 Opening & Recent Projects  ·  🟡 PARTIAL
- [x] Open a project into the editor
- [ ] Recent-projects persistence in user config (1.8); handle moved/missing projects
- **DoD:** recent list persists and self-heals when a project path is gone.
- **Log:** _(partial)_

### 6.5 Project Format & Configuration  ·  🟡 PARTIAL
`Engine/Project` reads/writes `.luma`.
- [x] `.luma` project load/save
- [ ] Full project layout: `Assets/ Config/ Scenes/ Scripts/ Shaders/ Materials/
      Audio/ Source/ Plugins/ Build/ Intermediate/ Saved/` (separate source vs generated)
- [ ] Per-project configuration (1.8 layering)
- **DoD:** creating a project lays out the full folder structure; generated files never
  mix with authored content.
- **Log:** _basic .luma done; full layout + config pending._

---
---

# PHASE 7 — TOOLING  ·  🔲 TODO

**Goal:** dedicated authoring tools built on Slate. Each is its own editor window/module.

**Depends on:** Phases 2 (materials/shaders), 3 (animation), 5 (asset system/content browser).
**Definition of phase done:** each tool creates/edits its asset type and the result is
usable in a scene.

### 7.1 Material Editor  ·  🔲 TODO
- [ ] Visual material graph (or param editor first) → produces material assets (2.4)
- [ ] Live preview sphere; texture/param inputs; save as asset
- **DoD:** author a material visually; assign it to a mesh; it renders.
- **Log:** _(pending)_

### 7.2 Shader Editor  ·  🔲 TODO
- [ ] Edit shader sources with compile (2.3) + errors in Problems; live reload
- [ ] Reflection-driven parameter exposure
- **DoD:** edit a shader in-editor, see errors inline, apply live.
- **Log:** _(pending)_

### 7.3 Animation Editor  ·  🔲 TODO
- [ ] Timeline/clip editing; state machine + blend tree graph (3.7)
- [ ] Preview on a skeletal mesh; animation events
- **DoD:** build a blend tree and preview transitions on a character.
- **Log:** _(pending)_

### 7.4 Terrain Tools  ·  🔲 TODO
- [ ] Heightmap terrain; layers/materials; sculpt + paint; foliage; LOD; collision
- [ ] Viewport + Inspector integration
- **DoD:** sculpt terrain, paint a material layer, and walk on it (collision).
- **Log:** _(pending)_

### 7.5 VFX Tools  ·  🔲 TODO
- [ ] Particle system component + editor; emitters, modules, GPU sim (arch)
- **DoD:** author a particle effect and place it in a scene.
- **Log:** _(pending)_

---
---

# PHASE 8 — PRODUCTION  ·  🔲 TODO

**Goal:** ship real games — package, optimize, profile, report crashes, extend via
plugins, and document the whole platform.

**Depends on:** all prior phases. **Definition of phase done:** a project packages to a
standalone runnable build; profiler + crash reporting work; plugins load; docs exist.

### 8.1 Packaging / Build Tooling  ·  🟡 PARTIAL
- [x] Cook/package a project into a standalone build (`Engine/Packaging`,
      `Luma::Packaging`): stages `LumaEngine.exe` + runtime DLLs, compiled
      `shaders/`, engine `Content/` + `Config/`, enabled-plugin Content/Config
      (policy from `Plugins::PlanGamePackage`), and the project's `.luma` +
      `Assets/` + `Config/` into an output folder, and writes a boot manifest
      (`LumaBoot.json`) pointing at the cooked project + startup scene
- [x] Trigger: CLI tool `Tools/LumaPackage` + editor **File ▸ Package Project**
      (output-dir + Development/Shipping choice)
- [x] Runtime honors the baked manifest: launched with no `--project`, it pins
      the engine root to the exe dir and mounts the cooked project directly
      (`Runtime/Sandbox/main.cpp`)
- [x] Smoke test (`Tests/Packaging/PackagingTests.cpp`): verifies the produced
      folder layout, manifest round-trip, and the source-tree clean guard
- [x] Exe-relative shader/`Content` resolution in the Vulkan renderer. New
      `RenderPaths::ShaderRoot()`/`ContentRoot()`
      (`Engine/Rendering/Vulkan/src/Vulkan/RuntimePaths.*`) prefer the exe-relative
      `shaders/` + `Content/` the packager stages next to `LumaEngine.exe`, and
      fall back to the compile-time `LUMA_SHADER_DIR`/`LUMA_CONTENT_DIR` in the
      editor and dev-tree run (no behavior change there). Verified 2026-12-08:
      packaged TestProject to `build/_pkgtest` and ran the staged exe — it logs
      `shader root resolved exe-relative` + `content root resolved exe-relative`,
      the full deferred renderer (all passes, SPIR-V from the staged `shaders/`)
      initializes, and it renders live world geometry through the scene's primary
      camera (RiverWaterfall meshes, lit, against the sky) with exit 0.
- [ ] Editor/Development/Debug/Shipping separation; incremental build; dependency tracking
- [ ] Build progress/logs/cancellation surfaced in-editor
- **DoD:** "Package" produces a runnable game folder that launches without the editor.
- **Log:** _2026-12-05 — cook/package pipeline + CLI + editor action + boot
  manifest + runtime honoring + smoke test landed._
  _2026-12-08 — renderer exe-relative shader/content resolution landed + verified
  with a staged package render. Remaining: build-config separation, in-editor
  progress, and a second-machine clean run._

### 8.2 Optimization  ·  🔲 TODO
- [ ] Evidence-driven: profile first, optimize measured bottlenecks
- [ ] Threading model (main/UI, render, asset, workers) with clear ownership
- [ ] Avoid per-frame allocations / UI rebuilds / render-thread stalls
- **DoD:** frame time stable; imports/shader compiles don't block the UI thread.
- **Log:** _(pending)_

### 8.3 Profiling  ·  🔲 TODO
- [ ] Profiler UI in Slate: CPU/GPU/frame/render/physics/audio/scripts/memory/asset-load
- [ ] Per-frame timing capture; memory counters (1.3 tie-in)
- **DoD:** the profiler shows CPU+GPU frame breakdown live.
- **Log:** _(pending)_

### 8.4 Crash Reporting  ·  🔲 TODO
- [ ] Crash handler → minidump + log to `Saved/Crashes/`; symbolication guidance
- **DoD:** a crash writes a dump + log and the editor can point the user to it.
- **Log:** _(pending)_

### 8.5 Plugin / Module System  ·  🔲 TODO
- [ ] Module architecture so `LumaPhysics/Audio/AI/Terrain/Networking/VR/Tools` build
      and load independently
- [ ] Plugin discovery/enable per project
- **DoD:** a plugin adds a component + editor panel without modifying the core.
- **Log:** _(pending)_

### 8.6 Documentation  ·  🟡 PARTIAL
`docs/Architecture/Foundation.md` + superpowers specs exist.
- [x] Foundation architecture doc; design spec + plan
- [ ] Per-subsystem docs (purpose, API, ownership, lifecycle, dependencies, extension
      points) under `docs/Architecture/{Rendering,Slate,Editor,Projects,Assets,Runtime,
      Scripting,Build,Development}/`
- **DoD:** each shipped subsystem has a doc page kept current with the code.
- **Log:** _foundation doc done; per-subsystem docs pending._

---
---

# Cross-cutting: Scripting (spans Phases 3/5/7)  ·  🟡 PARTIAL  *(XGraph node-graph in code)*

Not tied to one phase — the gameplay scripting layer that binds entities, components,
input, physics, audio, animation, AI, scenes, and serialization.
- [x] `Engine/XGraph` node-graph runtime: type registry, builtin node libraries
      (state-machine / third-person / framework nodes), generated registry catalog
- [ ] Choose/confirm the modular runtime story end-to-end (native-first; language later)
- [ ] `ScriptComponent` + lifecycle hooks (init/update/events) surfaced on entities
- [ ] Editor integration (attach graphs/scripts, edit exposed properties) verified
- **DoD:** a script drives an entity's behavior in play mode using input + physics.
  _(XGraph node runtime ✅ in code; component/editor wiring + play-mode proof pending.)_

# Cross-cutting: AI & Navigation (spans Phase 3/7)  ·  🟡 PARTIAL  *(grid A\*, not a navmesh)*
- [x] Pathfinding present: uniform **grid + A\*** with obstacles, links and agents
- [ ] Navigation **mesh** generation (Recast-style) — current pather is a grid, not a navmesh
- [ ] Behavior systems; perception; AI controllers not coupled to a game template
- **DoD:** an agent paths around obstacles on a generated navmesh.
  _(grid pathing ✅; true navmesh generation pending.)_

# Cross-cutting: Testing  ·  🟡 PARTIAL
Catch2 via ctest; Core (Assert, Log, Config, Event, LayerStack, Application,
**Memory**) + Project + Serialization + Scene + Math + Slate tests exist.
- [x] Core + Project + Serialization + Scene + Math + Slate + Memory tests
- [ ] Tests for Asset Registry, Renderer resource mgmt, Input, Physics
      abstraction, Project system, Build system
- **DoD:** critical systems have automated tests that run in CI/ctest.

---

## Suggested near-term order (fills the highest-leverage gaps first)

1. **1.9 Serialization + 3.2 property reflection** — unblocks scene save/load, the
   reflection-driven Inspector, and asset GUIDs. Highest leverage.
2. **4.4 Inter rollout + 4.8 design tokens** — the current active visual objective;
   makes the whole product look professional immediately (Project Browser + Editor).
3. **3.1 Scene hierarchy + serialization** and **5.8 Play/Stop with state isolation**.
4. **5.6 Asset Registry + import pipeline** → **5.4 Content Browser**.
5. **2.3 shader compile + hot reload**, **2.7 Camera component**, **5.7 rotate/scale gizmos**.
6. Then Physics (3.4) → Audio (3.5) → Animation (3.6), and on into Tooling/Production.

> Keep this ordering flexible — but always prefer finishing a foundational gap (Phase 1–3)
> before piling features onto an incomplete base.
