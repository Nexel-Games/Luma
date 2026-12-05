# Luminite Real-Time Path-Traced GI Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a per-pixel, denoised, hardware-ray-traced lighting layer (final-gather GI, reflections, ReSTIR direct lighting) on top of the existing RTXGI-DDGI radiance cache, giving a real-time Lumen-class look on RTX GPUs, and rename the feature `Lumenite → Luminite`.

**Architecture:** Hybrid (Approach B). DDGI stays as the infinite-bounce radiance cache. New per-pixel RT passes read the deferred GBuffer, cast 1 ray/pixel for GI (terminating into the DDGI cache), reflections, and ReSTIR direct lighting + RT shadows, write noisy signals, which NVIDIA NRD denoises before compositing into `lightAccum`. Capability-gated fallback to the existing software/DDGI paths on non-RT GPUs.

**Tech Stack:** C++17/Vulkan 1.3, GLSL RT/compute shaders, NVIDIA RTXGI-DDGI (vendored), NVIDIA NRD (to vendor), NVIDIA RTXDI (to vendor), CMake/MSVC, Catch2.

**Spec:** `docs/superpowers/specs/2026-12-04-luminite-realtime-pathtracing-design.md`

## Global Constraints

- Vulkan 1.3; deferred renderer in `Engine/Rendering/Vulkan`. New RT shaders in GLSL, matching existing `lumenite_*` shaders.
- Preserve `.luma` project/scene compatibility: after rename, serialization/reflection must **read both** old `"Lumenite*"` and new `"Luminite*"` keys; write new keys.
- No placeholders, stubs, hardcoded/faked results, or disabled validation. Every feature fully functional before its task is done.
- Performance claims only from a measured capture on the RTX GPU; never estimated.
- Keep the non-RT fallback and existing editor/serialization behavior working.
- Modular layout: feature code stays in its module (`Engine/Luminite`) + RHI/renderer integration points. Inspector asset slots use the engine asset picker. User-facing console via `LUMA_USER_*`, engine logs via `LUMA_LOG_*`.
- Maintain `docs/ReleaseAudit/PUBLIC_BETA_ROADMAP.md` Luminite entry and `.agent/STATUS-LUMINITE.md`.
- Work on branch `feature/luminite-realtime-pathtracing`; preserve unrelated in-flight changes.

## Review Focus

- **No hardware RT / unsupported device:** backend resolution must select a working fallback and never dispatch RT or crash/black-screen. → test in Task 7.
- **Old `.luma` scene with `Lumenite` keys (post-rename):** must deserialize unchanged. → test in Task 9.
- **Empty scene (no lights and/or no geometry):** RT/ReSTIR passes must produce no NaN/Inf and composite to a valid image. → test in Task 6.
- **Camera cut / teleport (large disocclusion):** temporal denoiser must reset history via motion/disocclusion, not smear. → test in Task 5.
- **Swapchain resize / resolution-scale change:** RT targets and NRD resources must be recreated to the new extent without leaks or validation errors. → test in Task 4.

---

## Task 0: Vendor NRD + RTXDI and wire the build

**Files:**
- Create: `ThirdParty/NRD/` (clone), `ThirdParty/RTXDI/` (clone)
- Modify: root `CMakeLists.txt`, `Engine/Rendering/Vulkan/CMakeLists.txt`
- Create: `docs/ReleaseAudit/third-party-licenses-luminite.md`
- Test: `Tests/Lumenite/LumeniteTests.cpp` (link/availability check)

**Interfaces:**
- Produces: CMake targets/variables exposing NRD and RTXDI include dirs + link libs to the Vulkan renderer; NRD integration headers available to `Engine/Rendering/Vulkan`.

- [ ] **Step 1:** Clone the two SDKs into their own empty dirs under `ThirdParty/`, pinned to a specific release tag/commit; record tag + license per SDK in `third-party-licenses-luminite.md`. Read each SDK's build docs before wiring.
- [ ] **Step 2:** Add NRD + RTXDI as CMake subdirectories/imported targets, built for Vulkan, linked into `LumaRenderVulkan`. Gate behind a `LUMA_ENABLE_RT_SDKS` option (default ON) so fallback-only builds still link.
- [ ] **Step 3:** Write a Catch2 test `luminite_sdk_headers_present` that includes one NRD and one RTXDI public header and asserts a version/constant, proving the include + link paths resolve.
- [ ] **Step 4:** Configure + build `LumaRenderVulkan` and the test target. Expected: links clean; `luminite_sdk_headers_present` PASS. No runtime behavior change.
- [ ] **Step 5:** Commit (`build: vendor NRD and RTXDI SDKs for Luminite RT`).

## Task 1: Confirm the DDGI hardware backend goes active on RTX

**Files:**
- Modify: `Engine/Rendering/Vulkan/src/Vulkan/RayTracing/VulkanLumeniteHardware.cpp` (fix any gaps blocking `m_active`)
- Modify: `.agent/STATUS-LUMENITE.md`
- Test: `Tests/Lumenite/LumeniteTests.cpp`

**Interfaces:**
- Consumes: existing `VulkanLumeniteHardware::Prepare/Record`, `LumeniteCapabilities`.
- Produces: a reliably `IsActive()==true` hardware DDGI path on supported HW; `LumeniteDiagnostics.activeBackend == HardwareRayTracing` when enabled.

- [ ] **Step 1:** Run the current engine on the RTX GPU with hardware Luminite enabled; capture `VulkanLumeniteHardware::Status()` and a viewport screenshot. Record whether `IsActive()` is true and GI is visible.
- [ ] **Step 2:** If not active, debug the specific failure (per `superpowers:systematic-debugging`) — TLAS build, SBT, descriptor writes, or volume creation — and fix the root cause. No faked activation.
- [ ] **Step 3:** Add a Catch2 test asserting backend resolution: given `hardwareRayTracingSupported=true`, enabled, with a probe volume, `ResolveBackend` returns `HardwareRayTracing`.
- [ ] **Step 4:** Build; run the test (PASS); re-capture the viewport showing DDGI GI active. Save before/after captures under `build/` captures.
- [ ] **Step 5:** Update `.agent/STATUS-LUMENITE.md` to the verified state and tick/adjust the roadmap Luminite line. Commit (`fix(luminite): verify hardware DDGI backend active on RTX`).

## Task 2: GBuffer / denoiser inputs

**Files:**
- Modify: `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`, `.../include/.../VulkanDeferredRenderer.h`
- Modify: `Engine/Rendering/Vulkan/src/Vulkan/PostProcess/Velocity.{h,cpp}` (if motion format needs adapting)
- Create: `Engine/Rendering/Vulkan/shaders/luminite_denoise_inputs.comp` (pack viewZ + normal-roughness if not already available)
- Test: Catch2 + validation capture

**Interfaces:**
- Produces: GBuffer-adjacent targets NRD requires — linear viewZ, packed normal+roughness, motion vectors (2D), all at render resolution — exposed to later tasks as `m_gBuffer.denoise{ViewZ,NormalRoughness,Motion}` views.

- [ ] **Step 1:** Read NRD's required-input spec; enumerate which inputs already exist (depth, normal, material, Velocity motion) vs. missing (linear viewZ, packed normal-roughness in NRD's encoding).
- [ ] **Step 2:** Write a compute pass (or extend GBuffer resolve) producing the missing inputs in NRD's expected formats. Add the targets to GBuffer create/destroy/resize.
- [ ] **Step 3:** Add a test asserting the new targets are created at swapchain extent and recreated on resize (drive `CreateGBuffer`/resize with two sizes; assert view handles valid + extent matches). Covers Review Focus "swapchain resize".
- [ ] **Step 4:** Build; validation clean; test PASS; capture a debug visualization of viewZ + motion to confirm content is sane.
- [ ] **Step 5:** Commit (`feat(renderer): add NRD denoiser input targets`).

## Task 3: Final-gather GI RT pass + NRD diffuse denoise + composite

**Files:**
- Create: `Engine/Rendering/Vulkan/shaders/luminite_finalgather.rgen/.rchit/.rmiss` (reuse `lumenite_gather.glsl` DDGI sampling)
- Create: `Engine/Rendering/Vulkan/src/Vulkan/RayTracing/LuminiteRayPasses.{h,cpp}` (per-pixel RT pass owner)
- Create: `Engine/Rendering/Vulkan/src/Vulkan/Denoise/NrdIntegration.{h,cpp}`
- Modify: `VulkanDeferredRenderer.cpp` (schedule pass + composite), lighting shader for indirect-diffuse input
- Test: Catch2 (NaN guard) + capture

**Interfaces:**
- Consumes: Task 1 TLAS + DDGI cache (`VulkanLumeniteHardware` AS/volume accessors), Task 2 denoise inputs.
- Produces: `LuminiteRayPasses::RecordFinalGather(cmd, frameSlot, view)` → noisy diffuse-indirect + hitT targets; `NrdIntegration::Denoise(cmd, signal, inputs)` → denoised target; a composited indirect-diffuse term in `lightAccum`.

- [ ] **Step 1:** Write the GI raygen: reconstruct world pos/normal from GBuffer, cosine-sample one indirect ray, trace, shade hit with direct + DDGI `gatherDDGI`, write radiance + hitT. Define the pass pipeline/SBT/descriptors in `LuminiteRayPasses`.
- [ ] **Step 2:** Integrate NRD (ReBLUR or ReLAX for diffuse) in `NrdIntegration`, feeding Task 2 inputs + noisy GI + hitT; obtain denoised diffuse-indirect.
- [ ] **Step 3:** Composite denoised indirect-diffuse into the deferred lighting result (new lighting-shader input + UBO flag), gated so it is additive to existing direct lighting without double-counting DDGI.
- [ ] **Step 4:** Add a Catch2 test for the CPU-side radiance guard helper (clamp/sanitize) proving NaN/Inf inputs become finite — covers empty-scene Review Focus at unit level.
- [ ] **Step 5:** Build; validation clean; test PASS; capture noisy-vs-denoised vs off, confirming visible high-frequency GI. Commit (`feat(luminite): per-pixel final-gather GI with NRD denoise`).

## Task 4: RT reflections pass + NRD specular denoise + composite

**Files:**
- Create: `Engine/Rendering/Vulkan/shaders/luminite_reflection.rgen/.rchit/.rmiss`
- Modify: `LuminiteRayPasses.{h,cpp}`, `NrdIntegration.{h,cpp}`, `VulkanDeferredRenderer.cpp`, lighting shader
- Modify/retire: existing partial `reflectionPipeline` in `VulkanLumeniteHardware` (fold into new pass)
- Test: capture + resize test extension

**Interfaces:**
- Consumes: Task 3 pass owner + NRD integration, GBuffer roughness/metallic.
- Produces: `LuminiteRayPasses::RecordReflections(...)` → noisy specular + hitT; denoised specular composited as the reflection term.

- [ ] **Step 1:** Write reflection raygen: GGX-importance-sample by roughness, trace, shade hit (direct + DDGI), write specular + hitT; roughness cutoff above which we fall back to DDGI/IBL specular.
- [ ] **Step 2:** Denoise specular via NRD (specular ReBLUR/ReLAX) with hitT; composite as the reflection contribution, replacing the old partial reflection pipeline.
- [ ] **Step 3:** Extend the resize test (Task 2) to assert reflection + GI RT targets recreate correctly on resolution-scale change.
- [ ] **Step 4:** Build; validation clean; tests PASS; capture mirror + rough reflections vs. previous reflection path. Commit (`feat(luminite): RT reflections with NRD specular denoise`).

## Task 5: ReSTIR direct lighting + RT shadows + SIGMA denoise

**Files:**
- Create (spike first): RTXDI integration in `LuminiteRayPasses` **or** `Engine/Rendering/Vulkan/shaders/luminite_restir_di.comp` (native path)
- Create: `Engine/Rendering/Vulkan/shaders/luminite_rt_shadow.rgen/.rmiss`
- Modify: `NrdIntegration` (SIGMA shadow denoiser), `VulkanDeferredRenderer.cpp`, lighting shader
- Test: Catch2 (history-reset logic) + capture

**Interfaces:**
- Consumes: TLAS, light list from `SceneView`, denoise inputs.
- Produces: `LuminiteRayPasses::RecordDirect(...)` → denoised direct lighting + shadow term for N lights.

- [ ] **Step 1 (bounded spike):** Attempt RTXDI (HLSL→SPIR-V via DXC, Vulkan). Timebox it. If incompatible, implement a **complete** native GLSL ReSTIR DI (RIS + temporal + spatial reservoir reuse). Record the decision in the spec §7.
- [ ] **Step 2:** Implement the chosen ReSTIR DI pass over all analytic lights; add RT shadow rays (or SIGMA-tracing) for the selected samples.
- [ ] **Step 3:** Denoise shadows/direct via NRD SIGMA; composite as the direct term, replacing/augmenting the raster direct lighting consistently (no double count).
- [ ] **Step 4:** Implement history-reset on disocclusion/camera-cut (motion + depth/normal rejection). Add a Catch2 test on the reservoir/history-validity helper proving a flagged disocclusion discards history. Covers Review Focus "camera cut".
- [ ] **Step 5:** Build; validation clean; test PASS; capture a many-light scene (dozens of lights) with crisp denoised shadows. Commit (`feat(luminite): ReSTIR direct lighting + RT shadows`).

## Task 6: Quality presets, debug modes, empty-scene robustness

**Files:**
- Modify: `Engine/Lumenite/include/.../Core/LumeniteTypes.h` (+ `.cpp`), `System/LumeniteSystem.{h,cpp}`, RHI `Renderer.h` (`LumeniteParams`)
- Modify: `LuminiteRayPasses` (budgets from quality), lighting/debug shaders
- Test: `Tests/Lumenite/LumeniteTests.cpp`

**Interfaces:**
- Consumes: all RT passes.
- Produces: `LumeniteBackend::HybridPathTraced`; ray/reservoir budgets + denoiser presets per `LumeniteQuality`; new `LumeniteDebugMode` values (noisy/denoised, reflection-only, direct-only, reservoir viz, ray heatmap).

- [ ] **Step 1:** Write failing tests: (a) each `LumeniteQuality` maps to the documented ray budget; (b) an empty scene (no lights, no geometry) produces finite params and the pass guards against zero counts.
- [ ] **Step 2:** Add the `HybridPathTraced` backend value + new params/debug enums (defaults preserve current behavior); wire budgets + debug outputs through the passes.
- [ ] **Step 3:** Build; run tests (PASS); capture each debug mode. Commit (`feat(luminite): quality presets and debug modes`).

## Task 7: Capability gating + fallback verification

**Files:**
- Modify: `Core/LumeniteTypes.cpp` (`ResolveBackend`), `System/LumeniteSystem.cpp`, `VulkanDeferredRenderer.cpp`
- Test: `Tests/Lumenite/LumeniteTests.cpp`

**Interfaces:**
- Produces: backend resolution that only selects `HybridPathTraced`/`HardwareRayTracing` when `hardwareRayTracingSupported`, else `SoftwareRadianceProbes`/`ScreenSpaceGI`/`Disabled`.

- [ ] **Step 1:** Write failing tests: with `hardwareRayTracingSupported=false`, requesting hybrid/hardware resolves to a software fallback and never dispatches RT. Covers Review Focus "no hardware RT".
- [ ] **Step 2:** Implement/confirm the gating; add a renderer guard that skips RT pass recording when the backend is a fallback.
- [ ] **Step 3:** Build; tests PASS; run once with RT force-disabled and capture the working fallback. Commit (`feat(luminite): capability gating and verified fallback`).

## Task 8: Measurement, tuning, Inspector controls

**Files:**
- Modify: Inspector panel (`Editor/panels/Inspector/src/Inspector.cpp`) + Luminite settings reflection
- Modify: `.agent/STATUS-LUMINITE.md`, roadmap
- Create: `docs/ReleaseAudit/luminite-perf-<date>.md`

**Interfaces:**
- Consumes: full pipeline.
- Produces: Inspector controls for the new settings; a measured perf report per quality preset on the RTX GPU.

- [ ] **Step 1:** Add Inspector controls for new Luminite settings, following existing conventions (asset-picker rule for any asset slot).
- [ ] **Step 2:** Capture frame-time per quality preset on the RTX GPU (GI/reflection/direct/denoise breakdown if available); write the perf report with measured numbers only.
- [ ] **Step 3:** Tune presets to hit real-time at target quality; re-capture. Update status + roadmap. Commit (`feat(luminite): inspector controls + measured perf`).

## Task 9: Rename Lumenite → Luminite (isolated, compat-preserving)

**Files:**
- Move: `Engine/Lumenite` → `Engine/Luminite`; `VulkanLumeniteHardware.*` → `VulkanLuminiteHardware.*`; shaders `lumenite_*` → `luminite_*`; `.agent/STATUS-LUMENITE.md` → `STATUS-LUMINITE.md`
- Modify: all namespaces `Luma::Lumenite`→`Luma::Luminite`, types `Lumenite*`→`Luminite*`, CMake target `LumaLumenite`→`LumaLuminite`, XGraph `LumeniteNodes` + registry/catalog, reflection/serialization, RHI `LumeniteParams`→`LuminiteParams`, roadmap/docs
- Modify: `Engine/Scene/src/ComponentReflection.cpp` / `LuminiteReflection.cpp` (alias table)
- Test: `Tests/Luminite/LuminiteTests.cpp`

**Interfaces:**
- Produces: identical functionality under the `Luminite` name; serialization reads old + new keys, writes new.

- [ ] **Step 1:** Write a failing test: a serialized scene buffer using old `"Lumenite"` component/field keys deserializes into the `Luminite` settings with expected values. Covers Review Focus "old .luma scene".
- [ ] **Step 2:** Add the alias table (old→new keys) to reflection/deserialization, writing new keys. Run the test (PASS) before the mechanical rename.
- [ ] **Step 3:** Perform the mechanical rename (dirs, files, namespaces, types, CMake targets, XGraph registry/catalog, shader names + references, docs). Keep the alias table.
- [ ] **Step 4:** Full configure + build; run the whole Luminite + engine test suite (green); load existing `TestProject.luma` and confirm it renders. Capture.
- [ ] **Step 5:** Commit (`refactor(luminite): rename Lumenite to Luminite with serialization compat`).

---

## Self-review notes

- **Spec coverage:** §2 goals map to Tasks 1–9; §7 SDKs → Task 0; §8 pipeline → Tasks 3/4/5; §9 data/API → Tasks 6/7; §10 rename → Task 9; §11 verification folded into each task's capture/test steps. No uncovered goal.
- **Types:** `LumeniteBackend::HybridPathTraced`, `LuminiteRayPasses::Record{FinalGather,Reflections,Direct}`, `NrdIntegration::Denoise`, denoise-input views are defined in the task that first produces them and referenced by name thereafter.
- **Review Focus:** all five pinned to owning tasks (7, 9, 6, 5, 4 respectively).
- **Proportion:** GPU passes are verified by build + Vulkan validation + measured capture rather than unit tests, which are reserved for CPU-side logic (backend resolution, serialization compat, budgets, NaN guards, history reset) — the testable decisions. This is deliberate, not a gap.
