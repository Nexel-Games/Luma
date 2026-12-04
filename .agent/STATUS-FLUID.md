# STATUS — GPU Particle Fluid Simulation (Engine/Fluid)

**Handoff checkpoint — written at the end of the first session.** Another agent
picks up from here. UE-style realism is the target; the production solver MUST
be GPU compute (user requirement). LumeX (formerly Loom) is a separate VFX
framework — do not merge fluid into it; reuse nothing from it except pattern
references.

Repo root: `D:\Luma Engine`. Git: `Engine/Fluid/` is untracked (`?? Engine/Fluid/`),
nothing else was modified. Build: MSVC + Ninja multi-config, presets
`msvc-debug/dev/release/shipping`; tests = Catch2 in `Tests/` (LumaTests target).

---

## 1. What exists right now (all untracked, NOT in the build yet)

`Engine/Fluid/` — new module, namespace `Luma::Fluid`. 15 files:

| File | State |
|---|---|
| `include/Luma/Fluid/FluidTypes.h` | DONE. Enums (`FluidSimulationMode`, `FluidSolverType` PBF only, `FluidSurfaceMethod`, `FluidDomainState`), `FluidSimulationHandle` (generation-safe), `FluidStatistics`. |
| `include/Luma/Fluid/FluidSimulationConfig.h` | DONE. Config + `Sanitize()`/`Validate()`, quality presets (Low/Med/High/Ultra), `ApplyQualityPreset`. |
| `include/Luma/Fluid/FluidMaterial.h` | DONE. Physical+visual liquid properties (`.lfluid` asset content), SerialValue round-trip declared. |
| `src/Core/FluidMaterial.cpp` | DONE. ToSerial/FromSerial (backward-compatible: missing fields keep defaults). |
| `include/Luma/Fluid/FluidParticlePool.h` + `src/Core/FluidParticlePool.cpp` | DONE. SoA pool: position/prevPosition/predictedPosition/velocity/density/lambda/invMass + id/materialId/domainId/flags/age/vorticity; `Add`/`SwapErase`/`Reset`. |
| `include/Luma/Fluid/FluidDomain.h` | DONE. Emitter/drain/force descs (cap 32 each), `FluidBoundaryMode`, `FluidBounds`, `FluidDomain` class (pool+config+material+emitters+drains+forces+stats+generation). |
| `include/Luma/Fluid/FluidSpatialGrid.h` + `src/Core/FluidSpatialGrid.cpp` | DONE. Exact collision-free sorted-cell grid (CPU reference). `PackCell` 21-bit/axis key math is the contract the GPU shader must mirror. `ForEachNeighbor` = 27 cells. |
| `include/Luma/Fluid/FluidKernels.h` | DONE. Poly6, SpikyGrad (returns negative), Viscosity kernel. Mirror formulas in GLSL. |
| `include/Luma/Fluid/IFluidSolver.h` | DONE. `IFluidSolver` iface + `FluidComputeContext` (opaque device/cmd/profiler ptrs, `allowCompute` flag) + `CreateFluidSolver(type)`. |
| `include/Luma/Fluid/IFluidCollisionField.h` + `src/Collision/AnalyticFluidField.cpp` | DONE. Collision field contract (SignedDistance/Resolve with normal+surfaceVelocity) + analytic plane/box/sphere impl (CPU reference + tests). |
| `include/Luma/Fluid/Solvers/CPUReferenceSolver.h` | DONE (header). |
| `src/Solvers/CPUReferenceSolver.cpp` | DONE. Full mass-normalized PBF density/lambda solve, negative `s_corr`, and two-pass vorticity confinement compile successfully. |

**Build plumbing completed:** `Engine/Fluid/CMakeLists.txt` defines `LumaFluid` /
`Luma::Fluid`; root CMake registers it after Waterscape. `Tests/Fluid/FluidTests.cpp`
is registered in `LumaTests` and links `Luma::Fluid`.

**2026-12-04 GPU work in progress:** `shaders/fluid/FluidCommon.glsl` and seven
compute stages (`Predict`, `HashClear`, `SpatialHash`, `Lambda`, `Correction`,
`Apply`, `Velocity`) compile successfully with `LumaShaders`. The exact packed
cell key uses two 32-bit words, so no unnegotiated shaderInt64 feature is needed.
These stages are NOT dispatched by Vulkan yet. The editor currently simulates
through `FluidSimulationService`'s CPU solver and submits sprites through the
existing particle rendering path. Do not describe this as GPU simulation until
Vulkan resource ownership, descriptors, dispatch/barriers, GPU state continuity,
and editor render output are implemented and runtime verified.

**NOT created yet:** any shader under `Engine/Rendering/Vulkan/shaders/fluid/`, the
`FluidSimulationService`, components, actors, API registration, tests, editor
UI, XGraph nodes, registration in root `CMakeLists.txt`, Waterscape
`simulationMode` field.

---

## 2. Engine architecture facts (verified by reading source — reuse these)

- **Module wiring** (copy Waterscape): `Engine/Waterscape/CMakeLists.txt`
  (`add_library(LumaWaterscape ...)`, `Luma::Waterscape` alias, links Core/Math/
  Serialization/Scene/Asset/CRXSH/EngineAPI + entt SYSTEM include). Root
  `CMakeLists.txt` registers each engine module with an
  `if(EXISTS .../CMakeLists.txt) add_subdirectory(...)` guard — add the Fluid
  line after the Waterscape block (~line 162).
- **Component registration**: `Engine/Waterscape/src/Components/WaterRegistration.cpp`
  — `ComponentDesc{id,displayName,category,tooltip,icon,owner}` +
  `registry.Register<T>(desc)`, returns `RegistrationSet`. Auto Inspector +
  serialization come from the registry (reflection handles it).
- **Actor templates**: `Engine/Waterscape/src/Actors/WaterActors.cpp` +
  `RegisterWaterActorTemplates(EntityTemplateRegistry&)`; spawn helpers
  `Spawn*(Scene&, name, pos)`.
- **Scene system**: `Engine/Waterscape/src/System/WaterscapeSystem.cpp` implements
  `ISceneSystem` (`OnPlayBegin/OnPlayEnd/FixedUpdate/Update`), registered via
  `RegisterWaterscapeSystem(SceneSystemRegistry&)` (order −10). Editor wiring
  lives in `Editor/LumaEditor/EditorScreen.cpp` lines 199–230 (components +
  templates + system + an InspectorDrawer for extra UI).
- **Unified API / auto XGraph nodes**: `Engine/Waterscape/src/API/WaterscapeApi.cpp`
  (FunctionBuilder pattern, `RegisterWaterscapeApi(ApiRegistry&)` idempotent per
  registry) is called from `Engine/XGraph/src/Bindings/EngineBindings.cpp:40`.
  Every registered API fn auto-becomes an XGraph node `xg.api.<ns>.<key>`
  (see `RegisterEngineApiBindings`) — fluid API functions get free nodes.
- **Dedicated XGraph nodes**: definitions are entries in
  `Engine/XGraph/src/Nodes/GeneratedRegistryCatalog.cpp` (~974 KB, `/bigobj`,
  `registry.RegisterNodeDefinition(std::move(d), "XGraphCatalog")` w/ BuildPin/
  BuildProp). Runtime bindings go in `Engine/XGraph/src/Nodes/WaterscapeNodes.cpp`
  style (`RegisterFluidBindings(NodeRegistry&)` called in
  `Engine/XGraph/src/Core/XGraphRegistry.cpp:224` next to
  `RegisterWaterscapeBindings(reg)`). Node ids look like
  `xg.fluid.*`; availability must be `ImplementationStatus::RuntimeBound` with
  a real binding — never register placeholder nodes.
- **Serialization**: `SerialValue` MakeObject/Find/AsFloat(default)/AsString(default)
  pattern from `WaterAssets.cpp` — missing fields default = backward compatible.
  Components reflected through ComponentRegistry serialize automatically.
- **GPU compute (critical, verified working today)**:
  - Shader sources: `Engine/Rendering/Vulkan/shaders/**`. GLSL 450,
    `#extension GL_GOOGLE_include_directive`, std430 storage buffers,
    push constants, `local_size_x = 64`. Compute examples: `cluster_build.comp`,
    `lumex/ParticleUpdate.comp`.
  - **Shader build registration**: `Engine/Rendering/Vulkan/CMakeLists.txt`
    foreach list at lines ~56–108 runs glslc `--target-env=vulkan1.3` →
    `${CMAKE_BINARY_DIR}/shaders/<name>.spv`. Add every `fluid/*.comp` there and
    add `shaders/fluid/FluidCommon.glsl` to the DEPENDS list.
  - Runtime load: `LoadShaderModule(device, m_shaderDir + "/....spv")`
    (`src/Vulkan/VulkanShader.cpp`).
  - Per-frame storage buffers: `CreateBuffer/DestroyBuffer` +
    persistent `.mapped` in `src/Vulkan/VulkanMemory.h`; per-frame-slot arrays
    `[kFrameSlots]` (kFrameSlots=2) like `m_lumexParticleBuffers[s]`.
    Compute pipeline+descriptor set+dispatch+barrier pattern: read
    `VulkanDeferredRenderer::RecordClusterCull` (line 2314) and
    `CreateLumeXVolumetricResources`/`RecordLumeXVolumetric` (lines 4754/5076)
    — that is the exact template to copy for the fluid solver pass.
  - GPU profiling: `VulkanGpuTimer` exists (src/Vulkan/Profiling/).
  - LumeX has GPU particle shaders (Spawn/Update/Collision/Compact/BitonicSort)
    but **no C++ executor dispatches them yet** (verified) — LumeX currently
    simulates on CPU in the renderer. Don't assume a GPU particle driver exists.
- **Tests**: `Tests/Waterscape/WaterscapeTests.cpp` is the model; registered in
  `Tests/CMakeLists.txt` (add `Fluid/FluidTests.cpp` + link `Luma::Fluid`;
  LumaTests already links RenderVulkan/XGraph/Waterscape).

---

## 3. CPU reference solver corrections (completed)

The prior draft review was resolved before compiling the module:

1. **Vorticity pass is garbage** (`ApplyViscosityAndVorticity`): the
   `gradOmegaMag` line is mathematically meaningless. Correct approach =
   two-pass: pass A computes ω_i per particle and stores magnitude into
   `pool.vorticity[i]`; pass B computes `N = Σ_j (ω_j−ω_i)∇W` and applies
   `f = conf · (N × ω̂)`.
2. **s_corr sign is wrong**: artificial pressure must be *negative*
   (`s_corr = −k·(W(r)/W(Δq))⁴`, k>0) so it attracts; the draft adds a positive
   term. Δq reference distance ≈ 0.2·h.
3. **Density/lambda units are inconsistent**: the draft folds mass into rest
   density but drops `m/ρ*` from the gradient sum and CFM. Use the full form:
   `ρ_i = Σ_j W_ij·m`; `C_i = ρ_i/ρ*−1` (ρ* = measured lattice density);
   `∇_j C_i = −(m/ρ*)∇W_ij`; `λ_i = C_i/(Σ_k|∇_k C_i|²+ε)` with
   `ε = cfmFraction·(m/ρ*)²·maxNeighbors·|∇W(h/2)|²`;
   `Δp_i = (1/ρ*)·Σ_j (λ_i+λ_j+s_corr)·∇W_ij`; clamp |Δp| ≤ 0.25·spacing.
4. Removed `Shutdown()`'s nonexistent `m_cells` member.
5. Removed unused `gradDot`/`neighborIndices` cruft.
6. Grid rebuilt once per substep (correct) but `SolveDensityConstraints`
   re-queries neighbors twice per iteration (density + correction) — acceptable
   for the reference solver; keep.

---

## 4. Remaining work, in order

1. **Expand CPU tests when the shared test output is unlocked**: grid/pool,
   material round-trip, config sanitation, and a finite rest-lattice solver
   test are now written. `LumaFluid` Debug built successfully on 2026-12-04.
   `LumaTests` Debug could not link because multiple unrelated existing Debug
   DLLs were locked (`LNK1104`, including editor outputs and `LumaFluidd.dll`).
2. **GPU solver (the headline)** — `Engine/Rendering/Vulkan/shaders/fluid/`:
   `FluidCommon.glsl` (GpuFluidParticle struct std430, hash/RNG, poly6/spiky,
   cell-key math IDENTICAL to FluidSpatialGrid::PackCell) then stages:
   `FluidEmit.comp` (consumes emitter commands + free-list compaction),
   `FluidPredict.comp`, `FluidSpatialHash.comp` (counting-sort cell table,
   atomicAdd, collision verification, overflow counter), `FluidDensity.comp`,
   `FluidLambda.comp`, `FluidCorrection.comp`, `FluidCollision.comp` (AABB +
   analytic collider buffer), `FluidVelocity.comp` (v=(x−x_prev)/dt + clamps),
   `FluidViscosity.comp` (XSPH + optional vorticity). Barriers
   (VK_PIPELINE_STAGE_COMPUTE → COMPUTE) between every stage — see
   RecordClusterCull. Dispatch = ceil(activeCount/64) with push constants.
4. **`VulkanFluidRenderer`** class (new `src/Vulkan/Fluid/`): owns per-domain
   GPU buffers (positions/predicted/velocity/density/lambda/counter/cell/
   collider/stats), creates compute pipelines + descriptor sets per frame slot,
   `RecordFluidSimulation(...)` called from `VulkanDeferredRenderer` frame
   (mirror RecordClusterCull placement), resolve hooks for Waterscape queries
   (async stats readback with documented 1-frame latency; AABB approximation
   for synchronous occupancy).
5. **FluidSimulationService** (scene-owned, `Engine/Fluid`): create/destroy via
   generation-safe handles, fixed-timestep accumulator w/ bounded catch-up,
   emitters (throttle at capacity + overflow event — never silently delete
   particles), drains, forces, material registry, quality/budget switching,
   play/pause/step/reset, stats. CPU fallback drives CPUReferenceSolver when
   `!context.allowCompute`.
6. **Waterscape integration**: add `simulationMode` (+fluid settings) to
   `WaterBodyComponent` (`Engine/Waterscape/include/.../WaterComponents.h`),
   default `Surface` = old behavior (backward-compatible loads).
   `WaterRenderBridge.cpp` must skip the plane in `ParticleFluid` mode.
   `EvaluateCameraUnderwater`/`IsUnderwater` must consult the fluid service in
   particle domains (avoid double buoyancy: Waterscape buoyancy skips bodies
   whose water body is particle-fluid).
7. **Rendering**: screen-space reconstruction first (particle depth+thickness
   splat → bilateral smooth → composite w/ scene depth respect), `FluidMaterial`
   visual props (absorption/scattering/foam/refraction), underwater via existing
   UnderwaterEffects fed by fluid occupancy. `DebugParticles` mode allowed for
   debug visualization only. World-space marching-cubes backend later.
8. **Components/actors/API/XGraph editor UI** per spec §13/§17: fluid
   components registration, actors (Domain/Volume/Emitter/Drain/Force), API
   namespace `Fluid` in EngineBindings.cpp, dedicated `xg.fluid.*` nodes +
   event nodes (enter/exit fluid, splash, capacity reached).
9. **Update `.agent/STATUS-FLUID.md`** as work lands; demo scenes (dam break,
   stairs, terrain flow, buoyancy, emitter/drain) under a Samples/Fluid area;
   profile CPU+GPU timings and record real numbers — never claim unverified.

## 5. Key design decisions made (keep consistent)

- Simulation state is scene-owned (`FluidSimulationService` per scene), never
  editor-owned; handle = {index, generation}.
- CPU reference solver exists purely for numerical validation + headless
  fallback; the production path is GPU compute shaders.
- Mass normalized via measured lattice rest density ρ* at init (keeps C==0 at
  rest for any h/spacing choice); physical rest density stays in config for
  buoyancy/gameplay.
- Fluid collision adapter reads CRXSH colliders on GPU from a compact collider
  buffer; never CPU-raycast per particle.
- Solver iface deliberately generic (`IFluidSolver`) so SPH/FLIP/APIC can land
  later; unimplemented solvers are NOT enumerable in the editor.
