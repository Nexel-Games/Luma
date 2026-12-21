# LumeX GPU Particle Simulation — build-agent notes

**Status:** code-complete and **VERIFIED on real hardware (2026-12-21).** Built and
run on a Windows 11 workstation — NVIDIA GeForce RTX 5060 (Vulkan 1.4.357), Vulkan
SDK 1.4.341.1 (`glslc` shaderc v2026.1), MSVC 14.52.37025, CMake 4.5.1. All shaders
compile, `LumaEditor` (Development) builds, and two `SimulationTarget::GPU` emitters
render GPU-simulated soft-dot particles under Vulkan validation layers with **no
VUID errors, no sync-hazards, no `VK_ERROR`**. See **"Verification result"** at the
bottom for the exact checks, the two fixes that were required, and what remains.

Originally written in a headless container with no GLSL compiler, no Vulkan SDK
usable for linking, and no GPU, so the notes below describe what to build-check, the
shader↔C++ contracts to validate, and the likely failure points. They held up: the
only build/run defects found were a descriptor-pool sizing bug and an unrelated
third-party toolchain break (both fixed), plus the documented follow-ups.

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

## What *was* verified in the authoring container

- CPU TUs compile clean (`clang++ -std=c++20 -Wall -Wextra`): service, scene system, RHI, module.
- The **update kernel's integration math** was ported to C++ and checked against the
  closed-form semi-implicit-Euler solution (gravity, drag, wind, aging all pass) — the
  shader's `ParticleUpdate.comp` integration is correct.

## Verification result (2026-12-21, RTX 5060)

Environment: Windows 11; NVIDIA GeForce RTX 5060, Vulkan 1.4.357; Vulkan SDK
1.4.341.1 (`glslc` shaderc v2026.1); MSVC 14.52.37025; CMake 4.5.1 (Ninja
Multi-Config, `Development`).

1. **Shaders (step 1).** All seven new/changed `.comp` compiled clean with
   `glslc --target-env=vulkan1.3 -I shaders -I shaders/lumex -I shaders/fluid`:
   `ParticleInit`, `ParticleToRender`, rewritten `ParticleUpdate` / `ParticleCollision`,
   plus `ParticleSpawn`, `ParticleCompact`, `ParticleBitonicSort`. No GLSL errors.
2. **Renderer + editor (steps 2–5).** `LumaEditor` links, exit 0.
   `GpuParticleSim.cpp`, the `VulkanDeferredRenderer.cpp` additions and the
   `EditorScreen::BuildSceneView` conversion compile with no warnings.
3. **Contracts.** Statically re-validated and confirmed at runtime: 80-byte
   `GpuParticle` (GLSL / `GpuParticleCpu` / `kParticleSize`); push-constant block
   sizes (Init 4, Spawn 64, Update 48, Collision 32, ToRender 48 bytes); descriptor
   binding shapes per pipeline; counters-buffer overloading via
   `vkCmdUpdateBuffer`/`vkCmdFillBuffer`; the sprite set layout (binding 0 = dense
   render buffer, 1 = shared identity alive-list, 2/4/5 image samplers, 3 material
   table); `VkDrawIndirectCommand{6, instanceCount, 0, 0}` drawn via `vkCmdDrawIndirect`.
4. **Run with validation layers.** Authored `TestProject/Assets/Scenes/GpuFireTest.lscene`
   (two `SimulationTarget::GPU` emitters, `FX_Fire` + `FX_Sparks`) and ran
   `LumaEditor --project … --vulkan-validation --play --capture-frame N --screenshot …`.
   Log shows `GpuParticleSim: GPU particle simulation ready`; the emitters render as
   **soft glowing dots tinted by particle colour** (built-in look), confirmed by a
   screenshot and a 5-frame time sequence (sparse → steady-state plume → frame-to-frame
   motion, proving the GPU update kernel integrates over time). **No VUID errors, no
   sync-hazards, no `VK_ERROR`** across multiple runs; the only validation output is the
   pre-existing benign "unused vertex Output is discarded" perf-info from the shared
   sprite shader (locations 2/4/10/11 — `vNormAge`/`vFluid`/`vMaterial`/`vFrameT`).

### Fixes required to build & run

- **Descriptor pool (likely-failure #3, under-sized the wrong way).** The sprite draw
  pool `m_gpuParticleDrawPool` in `CreateLumeXResources` declared only
  `STORAGE_BUFFER` descriptors, but each `m_lumexSetLayout` set also consumes 3
  `COMBINED_IMAGE_SAMPLER` (sprite texture, G-buffer depth, scene colour).
  `vkAllocateDescriptorSets` would fail `VK_ERROR_OUT_OF_POOL_MEMORY` and GPU emitters
  would silently never draw. Added a second pool size for the sampler descriptors.
- **Third-party toolchain break (unrelated to LumeX, pre-existing).** Newer MSVC
  14.52 emits C4834 (discarding a `[[nodiscard]]` result) in NVIDIA NRD's vendored
  `External/MathLib/ml.h`; NRD builds with `/W4 /WX`, so it was a hard error that
  stopped the whole build before any LumeX TU. Appended `/WX-` to the vendored `NRD`
  and `Rtxdi` targets from Luma's own `CMakeLists.txt` (Luma's own targets keep `/WX`).

No barrier, render-pass-placement, or GPU-only-material-table problems were observed —
the coarse barriers and the pass placement in `GpuParticleSim`/`VulkanDeferredRenderer`
passed the validation run as written.

### Remaining wiring (unchanged, still follow-ups — not blockers)

Sandbox + LumeX editor-preview scene-view builders; custom materials/flipbooks for GPU
emitters; `scene.deltaTime`; bitonic sort — see "Remaining wiring" above.
