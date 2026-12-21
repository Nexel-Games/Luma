# LumeX GPU Particle Simulation — build-agent notes

**Status:** code-complete, **unverified**. Written in a headless container with **no
GLSL compiler, no Vulkan SDK usable for linking, and no GPU**, so none of the
Vulkan C++ or GLSL below was compiled, linked, or run. The CPU-side pieces
(service, scene system, RHI struct) *do* compile with `clang++ -std=c++20 -Wall
-Wextra`. This note tells the build agent (which has the compiler + GPU) exactly
what to build-check, the shader↔C++ contracts to validate, and the likely
failure points.

## What this adds

LumeX simulation was 100% CPU (`LumeXService::StepEmitter`); the renderer only
uploaded CPU-collected sprites. This wires a real **GPU compute particle
simulation** for emitters whose `SimulationTarget` is `GPU` (opt-in; `Auto`/`CPU`
keep the proven CPU path). Per GPU emitter, per frame, entirely on the GPU:

```
init (once) -> spawn -> update -> collision -> compact -> to-render -> indirect draw
```

Each emitter owns a persistent GPU particle pool (particles + dead free-list +
compacted alive list + counters + indirect draw command + a render-layout
buffer).

## Files

Shaders (GLSL, `Engine/Rendering/Vulkan/shaders/lumex/`, all in the CMake shader
list):
- `ParticleCommon.glsl` — `GpuParticle` (5×vec4 = **80 bytes**), hashing, curl noise (pre-existing).
- `ParticleInit.comp` — **new**: zero pool, fill dead list, seed counters.
- `ParticleSpawn.comp` — pops dead slots, writes new particles (pre-existing).
- `ParticleUpdate.comp` — **rewritten**: integrates the whole pool (gravity/wind/curl/drag + aging), skips dead; no alive-list input.
- `ParticleCollision.comp` — **rewritten**: plane collision over the whole pool.
- `ParticleCompact.comp` — rebuilds alive list + dead list + `drawCmd.instanceCount` (pre-existing).
- `ParticleToRender.comp` — **new**: converts compacted sim particles → the renderer's sprite layout.
- `ParticleBitonicSort.comp` — present but **not dispatched** (v1 renders unsorted; fine for additive, document for alpha).

C++:
- `Engine/Rendering/Vulkan/src/Vulkan/LumeX/GpuParticleSim.{h,cpp}` — **new**, self-contained module (compiles against vendored Vulkan headers; only `-Wmissing-field-initializers` pNext warnings, same as the rest of the renderer).
- `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp` + `.h` — owns the module, inits it in `CreateLumeXResources`, `Shutdown` in `DestroyLumeXResources`, `SimulateGpuParticles` (compute, pre-pass) + `RecordGpuParticleSprites` (draw, in the sprite pass).
- `Engine/Rendering/RHI/include/Luma/RHI/Renderer.h` — `LumeXGpuEmitter` struct + `SceneView::gpuEmitters/gpuEmitterCount/deltaTime`.
- `Engine/LumeX/.../LumeXService.{h,cpp}` — `SimulationTarget` resolution, GPU spawn accounting in `Tick`, `CollectGpuEmitters`, `IsGpuInstance`, `GpuEmitterParams`.
- `Engine/LumeX/.../LumeXSceneSystem.{h,cpp}` — `CollectGpuEmitters` / `CollectActiveSceneGpuEmitters` passthrough.
- `Editor/LumaEditor/EditorScreen.{h,cpp}` — `BuildSceneView` converts `GpuEmitterParams` → `LumeXGpuEmitter` and sets `scene.gpuEmitters`.

## Build order (build-check these first)

1. GLSL: `glslc` each new/changed `.comp`. `ParticleToRender.comp`, `ParticleInit.comp`, and the rewritten `ParticleUpdate/Collision` are the risk.
2. `GpuParticleSim.cpp` (isolated; should already compile).
3. `VulkanDeferredRenderer.cpp` — the big one; the two new methods + 3 call-site edits + init/shutdown.
4. `LumeXService.cpp`, `LumeXSceneSystem.cpp` (compile clean here).
5. `EditorScreen.cpp` — the `BuildSceneView` conversion.

## Shader ↔ C++ contracts to validate

- **`GpuParticle` is 80 bytes** in `ParticleCommon.glsl`, the renderer's `GpuParticleCpu`, and `kParticleSize` in `GpuParticleSim.cpp`. All three must agree.
- **Counters buffer** (4×u32) is overloaded per pass, driven by host `vkCmdUpdateBuffer`/`vkCmdFillBuffer` in `GpuParticleSim::Simulate`:
  - `[0]`=aliveCount, `[1]`=deadCount persist across frames.
  - Before Spawn: host writes `[2]`=spawnCount, `[3]`=frameSeed.
  - Before Compact: host fills `[0..8)`=0 and writes `[2]`=capacity; `drawCmd`={6,0,0,0}.
- **Descriptor-set binding shapes** per pipeline (all storage unless noted) — see `GpuParticleSim::GetOrCreateDomain`:
  - Init/Spawn: 0=particles, 1=deadList, 2=counters.
  - Update/Collision: 0=particles.
  - Compact: 0=particles, 1=aliveOut, 2=deadList, 3=counters, 4=drawCmd.
  - ToRender: 0=particles, 1=aliveOut, 2=renderBuffer, 3=counters.
- **Sprite draw** (`RecordGpuParticleSprites`) binds the renderer's existing `m_lumexSetLayout` (verified from `CreateLumeXResources`): 0=particle buffer (**= GPU render buffer**), 1=alive indices (**= identity buffer**), 2=sprite texture, 3=material table, 4=depth, 5=scene colour. The render buffer is **dense** (`ToRender` writes `render[i]` for `i<aliveCount`), so binding 1 is the module's shared identity list `[0,1,2,...]`.

## Likely failure points (in order)

1. **Barriers.** `GpuParticleSim` uses coarse global `VkMemoryBarrier`s between passes and a compute→vertex/indirect barrier at the end. If validation complains, tighten to per-buffer barriers. Correctness should hold; this is a perf/validation concern.
2. **Render-pass placement.** `SimulateGpuParticles` MUST be outside a render pass (it is — called next to `RecordFluidSimulation`). `RecordGpuParticleSprites` MUST be inside the active sprite render pass (it is — called from inside `RecordLumeXParticles` after the CPU sprite draw). Verify `RecordLumeXParticles` isn't early-returning for a GPU-only scene (guard added: it also checks `gpuEmitterCount`).
3. **Transient draw descriptor pool.** `m_gpuParticleDrawPool` is `vkResetDescriptorPool`'d each frame; sized `kMaxDomains*2` sets. If a frame has many GPU emitters, bump it.
4. **Sprite material table for GPU-only scenes.** v1 uses `kNoSpriteMaterial` (built-in soft-dot look) for GPU emitters, so the material table is not required for them. Expect **soft glowing dots tinted by particle colour**, not textured/flipbook sprites, until custom materials are wired (see below).
5. **`vkCmdDrawIndirect`** reads `drawCmd` = `VkDrawIndirectCommand{vertexCount=6, instanceCount, 0, 0}`. Confirm the sprite vertex shader draws 6 verts/particle via `gl_InstanceIndex` (it does: `particles[aliveIndices[gl_InstanceIndex]]`).
6. **`vkFreeDescriptorSets`** in `DestroyDomain` requires the pool's `FREE_DESCRIPTOR_SET` flag (it's set).

## Remaining wiring (not done)

- **Sandbox + LumeX editor-preview scene-view builders** need the same ~40-line
  `GpuEmitterParams → LumeXGpuEmitter` conversion that `EditorScreen::BuildSceneView`
  has, or GPU emitters won't render there. (PIE in the editor is wired.)
- **Custom materials/flipbooks for GPU emitters:** set `LumeXGpuEmitter::spriteMaterial`
  via `m_lumexSpriteMaterials.IndexFor(*emitterConfig, ...)` (as the CPU sprite path
  does) and fill `emissive`/`baseColor` from the material. `ParticleToRender.comp`
  already bakes `materialEntry` and flipbook into the render layout; it just needs a
  real material index instead of `kNoSpriteMaterial`.
- **`scene.deltaTime`** defaults to 1/60 in `BuildSceneView` (no dt in scope there);
  pass the real frame dt for correct fast/slow playback.
- **Sorting** (ParticleBitonicSort) is not dispatched; add it before `ToRender` for
  correct alpha-blended ordering if needed.

## How to test on the GPU

1. `glslc` all shaders; build the renderer.
2. Author a LumeX system, set an emitter's **Simulation Target = GPU** (or spawn with
   `SpawnDesc::simulationTarget = SimulationTarget::GPU`).
3. Play: expect GPU-simulated soft-dot particles (gravity/wind/curl/drag + optional
   ground-plane collision) with **no per-particle CPU cost** (`LumeXService::Tick`
   does only spawn accounting for GPU instances).
4. Validate with Vulkan validation layers enabled; fix any barrier/descriptor
   complaints per the list above.

## What *is* verified here

- CPU TUs compile clean (`clang++ -std=c++20 -Wall -Wextra`): service, scene system, RHI, module.
- The **update kernel's integration math** was ported to C++ and checked against the
  closed-form semi-implicit-Euler solution (gravity, drag, wind, aging all pass) — the
  shader's `ParticleUpdate.comp` integration is correct.
