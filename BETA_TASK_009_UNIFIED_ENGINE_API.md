# BETA TASK 009 — Unified Engine API Framework

**Scope:** a new `Engine/API` module (`Luma::EngineAPI`) — the common gameplay-facing API
shared by C++, Lua and XGraph. Wraps existing engine services only; no editor-only dependency.
**Protected (untouched):** Landscape/Terrain, Lua interpreter, XGraph, C++ script compilation,
Physics, Character Movement, Runtime Audio, Navigation, Multiplayer, and all existing editor
tooling.

---

## 1. Framework architecture

A single layer between gameplay logic and existing engine systems:

```
C++ / Lua / XGraph  →  language bindings  →  Unified Engine API  →  Scene/ECS, Transform,
Assets, Animation, Camera, Lighting, Material, Time, Math, Events (existing engine)
```

The API is language-independent: each binding calls the **same** registered engine operation.
There is no second implementation of any gameplay operation per language, and no global "current
world" — all services are reached through an explicit `ApiContext`. Full design in
[docs/UnifiedEngineAPI.md](docs/UnifiedEngineAPI.md).

## 2. Implemented modules

Modular, one responsibility per file (no monolith): `Types`, `Result`, `Handles`, `Context`,
`Registration`, `Version`, and domains `Scene`, `Entity`, `Transform`, `Component`, `Asset`,
`Animation`, `Camera`, `Lighting`, `MeshMaterial`, `Time`, `MathApi`, `Logging`, `Events`, plus
`BuiltinRegistration`. ~4,000 lines across 20 headers + 17 sources.

## 3. Public API contracts

Every domain exposes typed C++ free functions returning `Result<T>` / `VoidResult`. Each wrapped
function is also registered (metadata + a single callable) and invocable generically. The typed
and registered paths are equivalent by construction (the registered callable forwards to the
typed function) and this is asserted by a test.

## 4. Registered function inventory (50 functions)

- **Scene (6):** CreateEntity, DestroyEntity, EntityCount, FindByName, RootEntities, InstantiatePrefab
- **Entity (8):** GetName, SetName, Duplicate, GetParent, SetParent, GetChildren, HasComponent, SetActive, IsActive
- **Transform (10):** GetWorldPosition, SetWorldPosition, Translate, GetEulerAngles, SetEulerAngles, Rotate, GetLocalScale, SetLocalScale, Forward, LookAt
- **Component (6):** Has, Add, Remove, Get, GetProperty, SetProperty
- **Asset (2):** Resolve, GetType
- **Animation (3):** Play, Stop, SetSpeed
- **Camera (2):** GetFieldOfView, SetFieldOfView
- **Lighting (3):** GetIntensity, SetIntensity, SetColor
- **Mesh (2):** GetMesh, SetMesh
- **Time (2):** DeltaTime, SetTimeScale
- **Math (4):** Dot, Cross, Normalize, Distance
- **Log (1):** Info

The typed C++ surface is broader than the registered subset (e.g. the full Transform utilities,
Camera world/screen conversion, Animation duration/blueprint, Material parameter reads); the
registered set is a representative, tested cross-section demonstrating the metadata-driven path.
Future systems register their functions the same way.

## 5. Registered type inventory

`ApiType`: Void, Bool, Int, Float, String, Vec2, Vec3, Vec4, Mat4, Color, Transform, Entity,
Component, Scene, Asset, Array. Math/asset types reuse `Luma::Math` and `Luma::AssetId`.

## 6. Runtime context architecture

`ApiContext` binds one `Scene` + an `Environment` (EditorAuthoring / PlayInEditor / Standalone /
EditorOnly), a permission bitmask, an owning thread, a host-supplied `TimeState`, and optional
services (asset registry, material library, job system, project, entity context). Scene identity
is assigned per live scene (`RegisterScene`/`ReleaseScene`) so handles validate scene ownership
and Play Mode cannot touch the authored scene.

## 7. Handle ownership model

Value-type handles, no raw pointers. `EntityHandle` (scene id + ECS index/version) gives
deterministic stale/recycled/cross-scene detection via the ECS version. `ComponentHandle`
(owner + hashed type) re-resolves each use, staying safe after removal/destruction/scene
replacement. `AssetHandle` resolves against the registry. `SceneHandle` is a per-live-scene id.

## 8. Error handling

`Result<T>`/`VoidResult` + `Status` (15 codes) + message. No exceptions cross the boundary; no
silent success on failure. Permission/thread/parameter/handle failures are all observable codes.

## 9. Thread restrictions

Pure functions are any-thread; all ECS/renderer mutations require the context's owning thread and
are validated before executing (`WrongThread` otherwise). Async asset resolve uses the engine Job
System; no new scheduler was added.

## 10. Extension architecture

Future subsystems register real functions into `Registry()` and real events into `Bus()` — the
same path the built-ins use. No empty Physics/Audio/Navigation/Networking APIs were created.

## 11. Source files created and modified

**Created:** `Engine/API/CMakeLists.txt`; `Engine/API/include/Luma/API/*.h` (Api, Result, Version,
Handles, Types, Context, Registration, Scene, Entity, Transform, Component, Asset, Animation,
Camera, Lighting, MeshMaterial, Time, MathApi, Logging, Events); `Engine/API/src/*.cpp` (Types,
Context, Registration, Events, Scene, Entity, Transform, Component, Asset, Animation, Camera,
Lighting, MeshMaterial, Time, MathApi, Logging, BuiltinRegistration);
`Tests/API/RegistryTests.cpp`, `Tests/API/SceneApiTests.cpp`, `Tests/API/RuntimeApiTests.cpp`;
`docs/UnifiedEngineAPI.md`.
**Modified:** `CMakeLists.txt` (add `Engine/API`), `Tests/CMakeLists.txt` (link `Luma::EngineAPI`,
add the three test files).
No Landscape, renderer, scene, or editor source was modified.

## 12. Automated tests (20 cases, 158 assertions — all pass)

Function-id stability + collision; builtin registration + metadata lookup; **typed vs
registered invocation equivalence**; arity + type validation; permission enforcement; owner-thread
enforcement (off-thread rejected, pure function allowed); runtime/editor availability gating;
version compatibility; entity handle liveness / staleness / recycling / cross-scene; entity name
+ hierarchy + cycle rejection + activation; transform read/write + direction vectors + LookAt +
non-finite rejection; component add/remove + reflection-driven property get/set + handle safety
after removal + type-info inference; invalid-entity error propagation; animation playback state;
camera projection + world/screen conversion + behind-camera failure + primary camera; lighting +
mesh access; time reporting + scale; math forwarding; event register/subscribe/dispatch/scoped
release/type-mismatch/unregistered; context isolation between authoring and play scenes.

All tests call real engine operations through the API — no mocked production functionality.

## 13. Build results

`ninja -f build-Development.ninja LumaEngineAPI` and `LumaTests` — both compile and link clean
under `/W4 /WX` (Development). The gameplay API links only `Luma::Core/Math/Scene/Asset` (public)
and `Material/Serialization/Jobs` (private); no editor module.

## 14. Regression results

Full suite: **1107 cases / 58,260 assertions, 1 failing.** The failure is **not** in this work:
`Tests/Scene/ComponentRegistryTests.cpp` asserts `builtins.Size() == 14`, but the count is now 15
because the concurrently-developed **Landscape** work has added `LandscapeAssetBlendComponent` to
`Engine/Scene/src/ComponentRegistry.cpp` (both that file and the test are uncommitted, in-progress
changes owned by that effort; the component is not in HEAD). Per the task rules I did not modify
Landscape's files or that test. This module registers no components and does not touch Scene, so
all 20 API cases pass and nothing else regressed.

## 15. Remaining genuine dependencies

- **Lua interpreter, XGraph editor/runtime, C++ gameplay-script compilation** — out of scope by
  the task; this framework provides the registration/invocation/metadata they will consume.
- **Interactive editor verification** — the API is library-level and fully covered by automated
  tests against real engine services; no interactive step is required for it.
- The Landscape component-count test above should be reconciled by whoever lands the Landscape
  change (update the expected count to 15).

## 16. Completion status

**COMPLETE.**

Every mandatory requirement is implemented against real engine services, modular, registered,
reflected, invocable, permission- and thread-guarded, error-typed, and tested (typed and
metadata-driven paths proven equivalent). No placeholders, no fake returns, no duplicate engine
systems, no unsafe pointer exposure, no monolithic file, no Landscape or unrelated subsystem
changes, and no expansion into Lua/XGraph/Physics. The single suite failure is a pre-existing,
in-progress Landscape change unrelated to this module.
