# Lighting Foundation (Clustered Deferred + LTC) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace Luma's fixed 16 zero-size-point light loop with a scalable clustered-deferred light pipeline and real LTC area lights (point/spot spheres, tube lines, rect area), fully exposed and tiered across GPU classes — the foundation for MegaLights and Luminite.

**Architecture:** Lights move from a fixed UBO array into a variable SSBO. A froxel grid (two compute passes) culls lights per 3D cluster so the deferred and forward passes evaluate only the lights touching each pixel. All light types are shaded with Linearly Transformed Cosines (LTC) for true area response, degrading to a representative-point approximation on the Low tier. A capability-tier layer negotiates cluster resolution, light caps, and LTC on/off from the device limits and the user's Graphics setting. Shadows are out of scope (Project B).

**Tech Stack:** C++20, Vulkan 1.3 (core compute + std430 SSBO + descriptor indexing; no new device extensions), GLSL, Catch2, CMake/Ninja/MSVC.

**Spec:** [docs/superpowers/specs/2026-11-29-lighting-foundation-clustered-ltc-design.md](../specs/2026-11-29-lighting-foundation-clustered-ltc-design.md)

## Global Constraints

- **No new Vulkan device extensions** — core 1.3 only (RT arrives in Project B). Verify: device still creates with `{VK_KHR_SWAPCHAIN_EXTENSION_NAME}` only.
- **Portable, not tailored to RTX 5060** — no hardcoded GPU/vendor assumptions; every path has a defined tier fallback and launches on a non-RT GPU.
- **Default-scene parity** — area size → 0 collapses every LTC form to today's punctual GGX result (within ε); a one-small-light scene renders visually equivalent to pre-change.
- **Lights unshadowed in Project A** — only the sun casts shadows (existing CSM, unchanged). Point/spot/tube/rect are unshadowed by design.
- **Additive, gated changes to the shared lighting descriptor set / `lighting_common.glsl`** — both the deferred lighting pass and the forward/translucent material pass must keep compiling and matching.
- **File-scoped commits only** — stage this project's files explicitly (never `git add -A`); lead `DarkKnight390` has unrelated uncommitted work.
- **No copied UE or LTC-reference engine code** — LTC lookup tables are self-generated/standard numerical data; shading code is ours.
- **Pure-math modules are GPU-free** and unit-tested; GPU passes are verified by clean build + validation-clean run + parity/visual.

## Review Focus

- **Empty scene (zero lights):** cluster cull + lighting must not divide-by-zero or read an empty/unbound SSBO. → Task 6 test.
- **Lights exceeding the per-cluster cap (256):** must clamp gracefully, never overflow the index buffer or corrupt neighbor clusters. → Task 6 test.
- **Degenerate/negative area shapes (radius/length/width ≤ 0):** collapse to punctual, no NaN/Inf. → Task 2 & Task 3 host tests; Task 7 visual.
- **Tier clamped below the requested one on a weak GPU:** emit a user-visible notice, apply the reduced dims, still render. → Task 4 test.
- **Area light viewed edge-on / from behind (N·L < 0, grazing V):** no negative or NaN irradiance; no light emitted from behind a one-sided emitter. → Task 3 host test; Task 7 visual.

---

### Task 1: Light data model (shape-aware) + serialization round-trip

**Files:**
- Modify: `Engine/Scene/include/Luma/Scene/Components.h` (`LightType`, `LightComponent`)
- Modify: `Engine/Scene/src/ComponentReflection.cpp` (register new fields)
- Modify: `Engine/Rendering/RHI/include/Luma/RHI/Renderer.h` (`SceneLight`)
- Modify: `Editor/LumaEditor/EditorScreen.cpp` (`BuildSceneView` light mapping — stage this hunk alone)
- Test: `Tests/Scene/LightComponentSerializationTests.cpp` (new; add to `Tests/CMakeLists.txt`)

**Interfaces:**
- Produces: `LightType { Directional, Point, Spot, Tube, Rect }`; `LightComponent` gains `f32 sourceRadius = 0.0f`, `f32 rectWidth = 1.0f`, `f32 rectHeight = 1.0f` (existing `f32 length` reused as tube/rect length). `SceneLight` gains `f32 sourceRadius = 0.0f`, `f32 sourceLength = 0.0f`, `f32 rectWidth = 1.0f`, `f32 rectHeight = 1.0f`; `u32 type` now uses `4 = Rect`.

- [ ] **Step 1: Write the failing test** — `Tests/Scene/LightComponentSerializationTests.cpp`, tag `[scene][lighting]`:

```cpp
TEST_CASE("LightComponent round-trips area-shape fields", "[scene][lighting]") {
    LightComponent in;
    in.type = LightType::Rect;
    in.sourceRadius = 0.25f; in.length = 2.5f; in.rectWidth = 1.5f; in.rectHeight = 0.75f;
    SerialValue sv = Serialize(in);              // use the project's existing component (de)serialize entry points
    LightComponent out = Deserialize<LightComponent>(sv);
    CHECK(out.type == LightType::Rect);
    CHECK(out.sourceRadius == Approx(0.25f));
    CHECK(out.length == Approx(2.5f));
    CHECK(out.rectWidth == Approx(1.5f));
    CHECK(out.rectHeight == Approx(0.75f));
}
```
Confirm the exact serialize/deserialize entry points by matching an existing component test in `Tests/Scene/`.

- [ ] **Step 2: Run it, verify it fails** — `build/bin/Development/LumaTests.exe "[scene][lighting]"` → FAIL (fields/enum absent).
- [ ] **Step 3: Add the enum value + fields** to `LightComponent` and `SceneLight` with the defaults above; register the new fields in `ComponentReflection.cpp` alongside the existing light fields; map them in `BuildSceneView`.
- [ ] **Step 4: Run it, verify it passes.**
- [ ] **Step 5: Build** editor + tests (`Scripts/_env.bat cmake --build build`); confirm clean.
- [ ] **Step 6: Commit** (stage: the 4 modified files + new test + `Tests/CMakeLists.txt`).

---

### Task 2: Cluster grid math (host module)

**Files:**
- Create: `Engine/Rendering/Vulkan/src/Vulkan/Clustered/ClusterGrid.h`, `ClusterGrid.cpp` (GPU-free; added to the Vulkan module's test-linked sources, as the PostProcess math modules are)
- Test: `Tests/Rendering/ClusterGridTests.cpp` (new; add to `Tests/CMakeLists.txt`)

**Interfaces:**
- Produces (namespace `Luma::Clustered`): `struct ClusterDims { u32 x, y, z; }`; `struct ClusterAABB { Math::Vec3 minV, maxV; }`;
  `u32 ClusterCount(ClusterDims)`;
  `u32 ClusterIndex(ClusterDims, u32 cx, u32 cy, u32 cz)`;
  `u32 SliceFromViewZ(f32 viewZ, f32 nearZ, f32 farZ, u32 slicesZ)` (exponential: `floor(log(z/near) / log(far/near) * slicesZ)`, clamped `[0, slicesZ-1]`);
  `ClusterAABB ComputeClusterAABB(ClusterDims, u32 cx, u32 cy, u32 cz, const Math::Mat4& invProj, f32 nearZ, f32 farZ, u32 screenW, u32 screenH)` (view-space AABB);
  `bool SphereIntersectsAABB(const Math::Vec3& c, f32 radius, const ClusterAABB&)`.
- This module is the tested reference; `cluster_build.comp` / `light_cull.comp` (Task 6) reimplement the same math in GLSL.

- [ ] **Step 1: Write the failing tests** — `Tests/Rendering/ClusterGridTests.cpp`, tag `[rendering][lighting]`:
  - `SliceFromViewZ` is monotonic non-decreasing across `near..far` and returns `0` at `near`, `slicesZ-1` at `far`.
  - `ClusterIndex` is a bijection over the grid (`0 .. ClusterCount-1`, no collisions) for a 16×9×24 grid.
  - `SphereIntersectsAABB`: a sphere centered inside hits; one `2·radius` beyond a face misses; one exactly touching a face hits.
  - `ComputeClusterAABB`: slice 0's `minV.z` ≈ `-nearZ` and adjacent slices are contiguous (max of slice k == min of slice k+1 in Z, within ε).
- [ ] **Step 2: Run, verify fail** (`[rendering][lighting]`) → link/compile fail (symbols absent).
- [ ] **Step 3: Implement** `ClusterGrid.{h,cpp}` with the signatures above. Z-slice uses the exponential formula; AABB from `invProj` unprojecting the froxel's screen-tile corners at the slice's near/far Z.
- [ ] **Step 4: Run, verify pass.**
- [ ] **Step 5: Commit** (stage: the 2 module files + test + `Tests/CMakeLists.txt`).

---

### Task 3: LTC area-light math (host module)

**Files:**
- Create: `Engine/Rendering/Vulkan/src/Vulkan/Lighting/LtcAreaLight.h`, `LtcAreaLight.cpp` (GPU-free)
- Test: `Tests/Rendering/LtcAreaLightTests.cpp` (new; add to `Tests/CMakeLists.txt`)

**Interfaces:**
- Produces (namespace `Luma::Ltc`):
  `f32 RectDiffuseFormFactor(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3 quad[4])` — clamped-cosine polygon irradiance (no LUT; the diffuse term shared with GLSL);
  `f32 SphereDiffuse(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3& center, f32 radius)`;
  `f32 LineDiffuse(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3& p0, const Math::Vec3& p1, f32 radius)`.
- These are the degeneracy/parity references; `ltc_common.glsl` (Task 7) mirrors them and adds the LUT-based specular term.

- [ ] **Step 1: Write the failing tests** — tag `[rendering][lighting]`:
  - **Degeneracy (Review Focus):** `SphereDiffuse(..., radius=0)` equals `max(dot(N,L),0)/d²` of a point light at `center`, within ε; `LineDiffuse(..., p0==p1, radius=0)` equals the same point result.
  - **Behind/edge-on (Review Focus):** a rect entirely below the surface (all 4 verts behind the tangent plane) → `RectDiffuseFormFactor == 0`; grazing config → finite, ≥ 0, no NaN.
  - **Known value:** a unit square 1 unit directly above `P` with `N` up gives the analytic form factor for that configuration (compute the expected constant, assert within ε).
  - **Negative shape guard:** negative `radius` is treated as 0 (no NaN).
- [ ] **Step 2: Run, verify fail.**
- [ ] **Step 3: Implement** `LtcAreaLight.{h,cpp}`.
- [ ] **Step 4: Run, verify pass.**
- [ ] **Step 5: Commit** (stage: 2 module files + test + `Tests/CMakeLists.txt`).

---

### Task 4: Capability tiers + negotiation

**Files:**
- Modify: `Engine/Rendering/Renderer/include/Luma/Renderer/RenderQuality.h` (tier + cluster/light-cap/LTC fields)
- Modify: `Engine/Rendering/Settings/include/Luma/Graphics/GraphicsSettings.h`, `src/GraphicsSettings.cpp` (user enum, ToString/FromString, ToRenderQuality, Sanitize)
- Create: `Engine/Rendering/Vulkan/src/Vulkan/Clustered/QualityNegotiation.h`, `.cpp` (pure clamp vs device limits; GPU-free)
- Test: `Tests/Rendering/QualityTierTests.cpp` (new; add to `Tests/CMakeLists.txt`); extend `Tests/Rendering` or `Tests/Settings` for the GraphicsSettings round-trip if a settings test file already exists.

**Interfaces:**
- Produces: `RenderQuality` gains `enum class QualityTier { Low, Medium, High, Ultra }`, `QualityTier tier = QualityTier::High`, `Clustered::ClusterDims clusterDims`, `u32 maxSceneLights`, `u32 maxLightsPerCluster`, `bool ltcAreaLights`. `GraphicsSettings` gains the user `QualityTier` + string conversions + `ToRenderQuality` filling those fields (defaults §5.3/§5.6: Low 12×7×16/1024/128/LTC off; Medium 16×9×16/2048/192/LTC on; High 16×9×24/4096/256/LTC on; Ultra 24×12×32/8192/512/LTC on).
  `struct DeviceLimits { u32 maxComputeInvocations; u64 maxStorageBufferRange; }`;
  `RenderQuality NegotiateQuality(RenderQuality desired, const DeviceLimits&, std::string* outNotice)` — clamps dims/caps to limits, fills `outNotice` (non-empty) when it downgraded.

- [ ] **Step 1: Write the failing tests** — tag `[rendering][lighting]`:
  - `ToRenderQuality` maps each `QualityTier` to its documented dims/caps/LTC flag.
  - `QualityTier` ↔ string round-trips; unknown string → default (High) via Sanitize.
  - **Tier clamp (Review Focus):** `NegotiateQuality` with limits too small for Ultra returns reduced dims AND a non-empty notice; with ample limits returns the input unchanged and an empty notice.
- [ ] **Step 2: Run, verify fail.**
- [ ] **Step 3: Implement** the fields, mappings, and `NegotiateQuality`.
- [ ] **Step 4: Run, verify pass.**
- [ ] **Step 5: Commit** (stage the 5 files + test + `Tests/CMakeLists.txt`).

---

### Task 5: GPU — lights in an SSBO (variable count)

**Files:**
- Modify: `Engine/Rendering/Vulkan/include/Luma/Rendering/Vulkan/VulkanDeferredRenderer.h` (SSBO members, extended CPU `GpuLight`)
- Modify: `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp` (create/fill SSBO, descriptor binding, `UpdateLightingSet`)
- Modify: `Engine/Rendering/Vulkan/shaders/lighting_common.glsl` (extend `Light`, read from SSBO, loop dynamic count)

**Interfaces:**
- Consumes: Task 1 `SceneLight` fields.
- Produces: a per-frame-slot storage buffer of `GpuLight` (std430 layout from §5.2) bound on the lighting set; `lighting.params.x` still carries the active light count. Clustering (Task 6) will replace the full-list loop with a per-cluster loop.

- [ ] **Step 1: Extend `GpuLight`** (CPU struct + GLSL `Light`) to the §5.2 layout (`posType, dirRange, color, spotShape(+sourceRadius), area(sourceLength,rectWidth,rectHeight,flags)`); keep them byte-identical (std430/C++ alignment check in a static_assert).
- [ ] **Step 2: Move lights out of the UBO** — create the SSBO per `kFrameSlots`, add a binding to the lighting descriptor set layout + pool, write it in `UpdateLightingSet`, fill it in the per-frame light loop (remove the hard `kMaxLights` clamp; clamp to `m_quality.maxSceneLights`). `lighting_common.glsl` reads lights from the SSBO; the shade loop is unchanged except its source.
- [ ] **Step 3: Build** editor + tests; confirm link-clean and **validation-clean** at runtime.
- [ ] **Step 4: Default-scene parity** — run the editor with the current default scene (one/few lights): frame is visually equivalent to pre-change. Run the full suite; confirm only the 2 known pre-existing failures.
- [ ] **Step 5: Commit** (stage the 3 renderer/shader files).

---

### Task 6: GPU — clustered culling passes

**Files:**
- Create shaders: `Engine/Rendering/Vulkan/shaders/clustered/cluster_build.comp`, `clustered/light_cull.comp`, `lighting/cluster_lookup.glsl`
- Modify: `Engine/Rendering/Vulkan/shaders/lighting_common.glsl` (+ the deferred lighting frag and the forward/translucent includer) to iterate per-cluster lights via `cluster_lookup.glsl`
- Modify: `VulkanDeferredRenderer.{h,cpp}` (cluster SSBOs, two compute pipelines, dispatch before the lighting pass, resize handling)
- Modify: `Engine/Rendering/Vulkan/CMakeLists.txt` (new shaders)

**Interfaces:**
- Consumes: Task 2 cluster math (mirrored in GLSL), Task 4 `clusterDims`/`maxLightsPerCluster`, Task 5 light SSBO.
- Produces: cluster-AABB SSBO, cluster-grid SSBO (`uvec2 (offset,count)` per cluster), global light-index SSBO; `cluster_lookup.glsl` providing `uint ClusterOf(vec3 fragCoord, float viewZ)` and an iterator over that cluster's light indices, bound on the lighting set for both passes.

- [ ] **Step 1: `cluster_build.comp`** — fills the cluster-AABB SSBO from `invProj` + dims (reruns only when dims/projection change). **`light_cull.comp`** — one invocation per cluster: tests each light's bound (sphere for point/spot; capsule-bound sphere for tube; rect bound-sphere) against the cluster AABB, appends indices to the global list via an atomic counter, writes `(offset,count)` to the grid, clamping to `maxLightsPerCluster`.
- [ ] **Step 2: Wire pipelines + dispatch** in the renderer (after G-buffer, before lighting), with barriers; recreate cluster buffers on resize.
- [ ] **Step 3: Consume in shading** — `deferred_lighting.frag` and the forward includer compute their cluster and loop only its lights via `cluster_lookup.glsl`.
- [ ] **Step 4: Review-focus tests (GPU, validation + visual):**
  - **Empty scene:** zero lights → no validation error, no NaN, renders ambient-only.
  - **Over-cap:** pack >256 lights into one cluster → clamps, no overflow/corruption (validation-clean; neighbor clusters unaffected).
- [ ] **Step 5: Build + validation-clean + parity** (small scene equals Task 5 result) + **many-lights visual** (hundreds of point lights, no perf cliff; optional cluster-occupancy debug view).
- [ ] **Step 6: Commit** (stage the new shaders, modified shaders, renderer files, CMakeLists).

---

### Task 7: GPU — LTC area shading

**Files:**
- Create shaders: `Engine/Rendering/Vulkan/shaders/lighting/brdf.glsl` (extract GGX/Smith/Fresnel from `lighting_common.glsl`), `lighting/ltc_common.glsl` (LTC rect/line/sphere evaluators), `lighting/light_shapes.glsl` (per-type dispatch → `front/back` lobes)
- Create: LTC LUT asset + loader under `Engine/Rendering/Vulkan/ltc/` (generate-at-configure or committed binary — builder's call; must be our data)
- Modify: `lighting_common.glsl` (`LumaSurfaceLighting` calls `light_shapes.glsl` per light), `VulkanDeferredRenderer.{h,cpp}` (upload + bind the two LUT textures), `CMakeLists.txt`
- Modify (if LTC off path): representative-point fallback in `light_shapes.glsl` selected by a tier flag in the UBO

**Interfaces:**
- Consumes: Task 3 degeneracy contract (GLSL mirrors it), Task 4 `ltcAreaLights` flag, Task 6 per-cluster light loop.
- Produces: area-shaded `front/back` lobes consistent with the existing `LumaLightLobes` contract so subsurface/clearcoat/foliage models still compose.

- [ ] **Step 1: Extract `brdf.glsl`** from `lighting_common.glsl` (no behavior change; build + parity to confirm the extraction is pure).
- [ ] **Step 2: LTC LUTs** — generate/embed the two 64×64 tables (`ltc_mat` RGBA32F, `ltc_amp` RG32F), upload at init, bind on the lighting set.
- [ ] **Step 3: `ltc_common.glsl` + `light_shapes.glsl`** — sphere (point/spot source radius), line/capsule (tube), rect (area) evaluators; dispatch by `posType.w`; spot cone + range window applied; LTC-off tier uses the representative-point path.
- [ ] **Step 4: Integrate** into `LumaSurfaceLighting` for both deferred and forward passes.
- [ ] **Step 5: Review-focus + parity (GPU):**
  - **Degeneracy:** all area sizes 0 → frame equals Task 6 punctual result within tolerance (default-scene parity preserved).
  - **Behind/edge-on:** rect/tube viewed edge-on and from behind → no light leak from the back face, no NaN (validation-clean + visual).
- [ ] **Step 6: Build + validation-clean + visual** on the 5060: Tube → long soft streak; Rect → soft box light; point/spot → soft specular with source radius. User sign-off.
- [ ] **Step 7: Commit** (stage new shaders, LUT asset+loader, modified shaders, renderer, CMakeLists).

---

### Task 8: Editor + Project Settings exposure

**Files:**
- Modify: `Editor/panels/ProjectSettings/src/GraphicsPages.cpp` (Quality-tier dropdown + advanced group: cluster resolution, max lights, lights/cluster, LTC toggle)
- Modify: `Engine/Scene/src/ComponentReflection.cpp` (group/label the light area-shape fields if the reflection UI supports grouping; else confirm they already draw)
- Verify only (no new code): Inspector draws the new `LightComponent` fields (reflected in Task 1); serialization round-trip proven in Task 1.

**Interfaces:**
- Consumes: Task 4 `QualityTier` + `GraphicsSettings`; Task 1 reflected fields.

- [ ] **Step 1: Add the Graphics-page controls** — tier dropdown (`Low/Medium/High/Ultra`) bound to `GraphicsSettings`; advanced override group for the exposed dims/caps/LTC flag.
- [ ] **Step 2: Inspector grouping** — ensure Tube/Rect shape fields show under a clear "Area / Shape" grouping; hide irrelevant fields per type if the reflection system allows, else leave all visible.
- [ ] **Step 3: Build** editor; **visual**: change tier at runtime → cluster/light behavior changes; add a Rect/Tube light → its shape fields appear and edit live.
- [ ] **Step 4: Commit** (stage the 2 files).

---

## Self-review notes

- **Spec coverage:** §5.1 light model → T1; §5.3 clustering math → T2, GPU → T6; §5.4 LTC → T3 (math) + T7 (GPU+LUT); §5.2 SSBO → T5; §5.5 shader library → T6/T7 file layout; §5.6 tiers/negotiation → T4; §5.7 settings/editor/serialization → T8 + T1. §6 risks mapped to Review Focus + parity steps. All covered.
- **Review Focus:** empty scene (T6), over-cap (T6), degenerate shapes (T2/T3/T7), tier clamp (T4), behind/edge-on (T3/T7) — each pinned to an owning task's test.
- **Type consistency:** `ClusterDims`/`ClusterAABB` defined in T2 and reused by T4/T6; `GpuLight` layout fixed in T5 and extended-shading in T7 reads the same fields; `QualityTier` defined in T4 used in T8.
- **Proportion:** plan carries interface/test decisions only; GPU bodies left to the implementer who knows the renderer. Shadows explicitly excluded (Project B).
