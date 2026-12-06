# Task 010 — CRXSH Physics Framework — STATUS

Spec: `docs/CRAXSH-Physics` (56 sections). Source SDK: `D:\Luma Physics SDK`
(migration source, must stay intact). Branch: `agent/T-010-crxsh-physics`.

## Active task
Port the standalone Luma Physics SDK into the engine as the CRXSH Physics
Framework (`Engine/CRXSH`, namespace `Luma::CRXSH`), make it path-independent,
integrate with ECS/scene/assets/editor, complete missing capabilities, test.

## Milestone progress
- **A — SDK migration: DONE & VERIFIED.**
  - 70 kernel files copied to `Engine/CRXSH/{include/Luma/CRXSH,src}`.
  - Namespace `LumaPhysics` → `Luma::CRXSH`; include root `LumaPhysics/` →
    `Luma/CRXSH/` (mechanical, no residual tokens).
  - `Engine/CRXSH/CMakeLists.txt` → `LumaCRXSH` / `Luma::CRXSH`, links
    `Luma::Flags`, builds clean under engine `/W4 /WX` as a SHARED DLL.
    (Fix: removed a redundant `#define _CRT_SECURE_NO_WARNINGS` in
    SceneSerializer.cpp that collided with Luma::Flags.)
  - Registered in top-level `CMakeLists.txt` after `Engine/Scene`.
  - Tests: original SDK GoogleTest suite preserved+adapted under
    `Engine/CRXSH/tests/unit/` (opt-in `LUMA_CRXSH_BUILD_SDK_TESTS`, needs
    network for gtest). Engine-native Catch2 focused tests in
    `tests/CrxshKernelTests.cpp` → target `LumaCRXSHTests`, **4/4 green
    (24 assertions)**: handle lifecycle, gravity integration, static bodies,
    raycast-hits-sphere (distance 4.5 ±0.05).
  - Verified: `LumaCRXSH.dll` (1.6 MB) builds; `LumaCRXSHTests.exe` passes.

- **D — engine integration: CORE DONE & VERIFIED.** (`Engine/CRXSH/integration/`,
  target `LumaCRXSHEngine` / `Luma::CRXSHEngine`, links Scene/Core/Math/Serialization.)
  - Components (namespace `Luma`, reflected + serialized): `RigidBodyComponent`
    (+`BodyMotionType`), `BoxColliderComponent`, `SphereColliderComponent`,
    `CapsuleColliderComponent`. Reflection in `PhysicsReflection.cpp`.
  - `PhysicsSceneSystem : ISceneSystem` — owns one kernel `PhysicsWorld` per play
    session; OnPlayBegin builds bodies/colliders (collider-only entity ⇒ Static),
    FixedUpdate pushes kinematic transforms in → steps → writes dynamic transforms
    back (pos + Y·X·Z Euler), OnPlayEnd releases. Math boundary in `PhysicsConvert.h`
    (reuses engine `Math::EulerYXZDegrees` / `Quat::FromAxisAngle`).
  - `RegisterCrxshPhysics(...)` registers the 4 components + the scene system.
  - Tests (`LumaCRXSHIntegrationTests`, **3/3 green, 16 assertions**): dynamic
    sphere falls from y=5 onto static ground → rests at y≈1.0 (real sim + write-back
    + Play lifecycle); static body holds; components register + reflection round-trip.
  - ctest: both `LumaCRXSHTests` + `LumaCRXSHIntegrationTests` pass (added early
    `enable_testing()` in top CMake so module-local tests register).

- **C — functionality surface: SUBSTANTIAL, VERIFIED (headless).**
  - Collision layers/filtering: `layer` + `collidesWith` mask on every collider,
    wired to kernel `CollisionFilter`. Test: masked body falls through geometry.
  - Triggers: `isTrigger` → sensor; events fire, no physical response. Test green.
  - Events: `PhysicsSceneSystem` is the kernel collision listener; translates
    handles→entities into a per-session queue. `DrainContactEvents(scene)` →
    `PhysicsContactEvent{type,a,b,point,normal}`. Test: CollisionEnter + TriggerEnter.
  - Runtime API on the system: `Raycast` (→ `PhysicsRayHit{entity,...}`),
    `ApplyImpulse`/`ApplyForce`/`Set`/`GetLinearVelocity` by entity. Tests green.
  - `LumaCRXSHIntegrationTests`: now **8/8 green, 26 assertions**.
  - Headers: `PhysicsEvents.h`; extended `PhysicsSceneSystem.h`.

- **B — joints: DONE & VERIFIED.** `JointComponent` (kind Distance/BallSocket/Hinge/
  Slider; connected body by **entity name**, empty = world anchor via a static anchor
  body; local/connected anchors, axis, distance+stiffness+damping, limits deg/m,
  motor). Built in a 2nd OnPlayBegin pass after bodies. Reflected + registered as
  "Joint". Test: distance-joint-to-world holds a body up vs. free fall (`9/9`, 29
  assertions). **Kernel note:** distance-joint `stiffness` is the impulse scale —
  `1.0` = fully rigid; `>1` diverges (NaN). Cross-entity refs are by name because
  component read/write can't see the serializer's entity-index map, and names match
  the existing `CameraComponent`/`targetCamera` precedent (first match wins).

- **D — Unified Engine API: DONE & VERIFIED.** `Luma::API::PhysicsApi` (in the
  physics module, so `Engine/API` stays physics-free; `LumaCRXSHEngine` links
  `Luma::EngineAPI`): `Raycast`, `ApplyImpulse/Force`, `Set/GetLinearVelocity`,
  `DrainContactEvents`, over an `ApiContext` with permission + owner-thread checks.
  Reaches the live world via `ActivePhysicsSystem(Scene&)`. Tests `LumaCRXSHApiTests`
  **3/3, 10 assertions**. CMake: `Engine/CRXSH` now registered AFTER `Engine/API`.
- **E (started) — character controller: DONE & VERIFIED.**
  `PhysicsCharacterControllerComponent` (kinematic capsule; config reflected, input
  transient). Driven each FixedUpdate from `moveInput`/`jumpRequested`; position
  written back; `IsCharacterGrounded`/`ActiveCharacterCount`. Test: settle→grounded→
  walk (integration suite **10/10, 33 assertions**).

- **E — vehicle: DONE & VERIFIED.** `VehicleComponent` (chassis = entity's own
  dynamic body; 4 wheels derived from track/wheelbase/mount params, front steer, AWD;
  transient throttle/steer/brake). Driven before the world step; `ActiveVehicleCount`
  / `GetVehicleForwardSpeed`. Test: full throttle 3 s → rolls >2 m/s and travels >2 m,
  stays upright (integration suite **11/11, 39 assertions**).

- **RHI dynamic-mesh hook: DONE & VERIFIED (builds whole-engine).** Added
  `SceneRenderer::UpdateDynamicMesh(MeshHandle, const MeshData&)` (base no-op default
  so backends degrade gracefully), implemented in `VulkanMeshCache::Update` (uploads
  fresh vertex/index buffers, retires the old via the existing 3-frame retirement so
  it's frames-in-flight safe) and `VulkanDeferredRenderer::UpdateDynamicMesh` (guards
  built-in primitives). **LumaEditor.exe links** with the change — non-breaking.
- **E — cloth: DONE & VERIFIED.** `ClothComponent` (XPBD sheet; resolution/size/
  mass/compliance/pinning/collision reflected). Built in OnPlayBegin, stepped inside
  `world->step`; `GetClothRenderMesh(scene, entity, MeshData&)` returns the current
  deformed surface (positions+normals+indices → MeshVertex). Test: a corner-pinned
  horizontal sheet sags in the middle under gravity, topology stable (integration
  suite now **12/12, 46 assertions**).

- **E — soft body: DONE & VERIFIED.** `SoftBodyComponent` (XPBD tetrahedral volume),
  mirrors cloth: built at play-begin, stepped in `world->step`,
  `GetSoftBodyRenderMesh` returns the deformed surface. Test: a jello cube falls, its
  surface drops >0.5 m and is caught by ground collision, topology stable (integration
  suite now **13/13, 54 assertions**).

- **EDITOR WIRING + per-frame GPU bridge: DONE (builds; visual run pending).**
  - `CrxshDeformableRenderer` (`integration/.../DeformableRenderBridge.{h,cpp}`):
    uploads a dynamic mesh per cloth/soft-body entity, rewrites it each Play frame
    via `SceneRenderer::UpdateDynamicMesh`, appends an identity-model draw instance;
    `Clear()` releases on stop.
  - `EditorScreen` now: (a) `m_physicsRegistrations = RegisterCrxshPhysics()` at
    init (plugin-host setup) — so **all** CRXSH physics runs in Play Mode and the
    components appear in Add Component; (b) calls `m_crxshDeformables.Sync(...)` after
    `BuildInstances` during Play; (c) `Clear(...)` in `StopPlay`. Linked
    `Luma::CRXSHEngine` into `LumaEditor`.
  - **LumaEditor.exe builds & links.** Visual confirmation (cloth/soft-body on
    screen, rigid bodies falling in Play) needs a user run — I can't see the screen.

## Next action
- **Physics visual debugger: IMPLEMENTED + BUILD/TEST VERIFIED; interactive toggle check pending.**
  - `PhysicsDebugDraw.{h,cpp}` draws scaled/oriented box, sphere and capsule
    colliders; orange triggers; character capsules; vehicle wheel/suspension guides.
  - Cloth and soft bodies draw points + surface/structural edges from live Play
    meshes, with authoring-mode rest-shape fallbacks.
  - Viewport `Show > Physics Debug` exposes independent `Collision Shapes` and
    `Deformable Points & Edges` toggles; `EditorScreen` submits them through the
    existing depth-tested `DebugDrawer()` path.
  - `LumaEditor.exe` builds. `LumaCRXSHIntegrationTests`: **15/15 green, 57
    assertions**, including focused debug-draw tests.
  - Rebuilt editor was launched and the real CRXSH cloth scene inspected. The
    final menu-toggle screenshot was not taken because user input took control of
    the editor window during automation; do not interfere with that session.
  - Mesh/plane/cylinder collider components do not exist in the integration yet;
    add real components + kernel shape support before visualizing them.
- **Visual verification:** run the editor, drop a cloth/box/soft-body, press Play.
- **Fluid is a different shape:** `CRXSH::Fluid::FluidSimulator` is STANDALONE (not in
  PhysicsWorld), stepped separately, and renders as PARTICLES (`extractRenderData` →
  positions+densities), not a dynamic mesh. Needs a point/instanced particle render
  path in the renderer — a separate capability from the mesh hook. Defer.
- **Ragdoll:** needs the skeletal/Rig system (bones→skeleton joints).
- **PhysicsApi:** add `MoveCharacter`/`SetVehicleInput`.
- **PhysicsApi:** add `MoveCharacter` / `IsGrounded`.
- **D asset:** Physics Material `.lphysmat` — needs Project/VFS path resolution in the
  scene system (colliders carry friction/restitution inline already; convenience).
- **Editor wiring (deferred — touches lighting WIP):** `RegisterCrxshPhysics()` at
  editor/runtime startup; Inspector custom drawers; Physics settings page; Show →
  Physics debug draw via `DebugDrawer()`.
- **F:** perf measurements, docs, interactive editor scenes A–E (§50).
- **Deliverable:** `BETA_TASK_010_CRXSH_PHYSICS_FRAMEWORK.md` (spec §55) at completion.

### Not START HERE anymore — D core landed. Original D notes:
- **Milestone D — engine integration:** ECS components
  (RigidBody + Box/Sphere/Capsule colliders), reflection + serialization, a
  `Luma::CRXSH` scene system (`ISceneSystem`) that builds a `PhysicsWorld` from
  the play copy on `OnPlayBegin`, steps in `FixedUpdate`, writes transforms back,
  and tears down on `OnPlayEnd`; Inspector drawers; Physics project settings;
  Unified Engine API surface. Study: `Engine/Scene/include/Luma/Scene/`
  (`SceneSystems.h`, `ComponentRegistry.h`, `ComponentReflection`, `Hierarchy.h`),
  `Engine/API`, `Editor/panels/Inspector`, `InspectorDrawers()`.
- Then B/C gaps (filtering/triggers/CCD/joints/queries/events as components),
  E (character/ragdoll/cloth/soft/vehicle/destruction/fluid/buoyancy exposure),
  F (settings/debug draw/perf/docs). See spec §51 milestones + §54 gate.

## Notes / decisions
- Kept kernel's internal `Luma::CRXSH::Math` (distinct from engine `Luma::Math`);
  convert at the ECS boundary. Spec §5 allows keeping internal algorithm names.
- Working tree also holds the user's unrelated lighting-branch changes; CRXSH
  work is isolated under `Engine/CRXSH/**` + one registration hunk in top
  `CMakeLists.txt`. Not committed yet to avoid entangling lighting changes.
