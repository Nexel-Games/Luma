# Design — Lighting Foundation: Clustered Deferred + LTC Area Lights

**Project A of 4** (Luminite roadmap: A Lighting Foundation → B Ray-Traced Shadows → C MegaLights → D Luminite GI/reflections).
Date: 2026-11-29 · Branch: fresh `feature/lighting-foundation` off current state · Status: **APPROVED 2026-11-29**

> **Confirmed decision (2026-11-29):** Project A ships the new point/spot/tube/rect lights **unshadowed**; all shadowing (RT + fallback) is Project B. Sun CSM stays as-is. "Advanced" = LTC area shading + clustered culling (IES/cookies/volumetrics left as hooks, not built).

---

## 1. Intent and why

Luma's lighting today is a fixed 16-light loop of **zero-size point sources**. Only the sun casts shadows; point/spot have none; `Tube` is an enum that the shader shades "as a point light for now"; there is no rect area light. This is the floor MegaLights and Luminite must stand on, so it has to become a real, scalable, physically-grounded lighting system first.

This project delivers that foundation:

1. **Real light types with area shading.** Point and spot become small **spheres** (soft specular, soft contact), **Tube** becomes a true **line/capsule** emitter (fluorescent bulbs, light strips, neon), and a new **Rect area** light (softboxes, screens, windows). All via **LTC** (Linearly Transformed Cosines), the same method UE uses — so a tube reads as a long soft highlight streak, not a dot.
2. **Scalability: clustered deferred culling.** Replace the 16-light cap with a froxel light grid so the shader only evaluates lights touching each pixel — thousands of lights. This is the exact many-light list MegaLights (Project C) consumes, so none of it is throwaway.
3. **Portability via capability tiers.** RT comes in Project B. This project is **GPU-agnostic** and must run everywhere — the clustered path and LTC degrade by quality tier, never by hard GPU requirement.
4. **Full exposure.** Every meaningful property surfaced in the Inspector (per-light) and Project Settings (global quality), serialized and round-tripped.

**Why now:** the user is building toward MegaLights + Luminite; those need a many-light list and real area emitters that the current renderer cannot provide. The user explicitly chose clustered deferred + LTC (Approach 1) and requires it built for *multiple* GPU classes, not tailored to their RTX 5060.

## 2. Goals / non-goals / anti-goals

**Goals**
- Point, Spot, Tube, Rect lights all physically shaded with LTC area response (diffuse + specular).
- Clustered light culling; soft global cap configurable by tier (default 4096 scene lights, 256 per cluster).
- No regression to the default-look scene: with one small analytic light the frame is visually equivalent to today (area size → 0 collapses LTC to the current punctual result).
- Capability/quality-tier layer that picks cluster resolution, per-cluster light cap, and LTC on/off from a negotiated GPU tier + user setting.
- All properties exposed (Inspector + Project Settings) and serialized.
- Modular shader library: one file per concern, no artificial count limit.

**Non-goals (this project)**
- Ray tracing, RT shadows, denoising (Project B).
- Shadows for point/spot/area lights of *any* kind — this project ships these lights **unshadowed** (sun CSM stays as-is). Shadows are Project B's whole purpose. *(Called out explicitly so it's a conscious scope line, see §6 risk.)*
- MegaLights stochastic sampling / ReSTIR (Project C).
- GI, reflections, surface cache (Project D).
- IES profiles, light functions/cookies (follow-up; hooks left but not built).

**Anti-goals (failure even if it "works")**
- Any path hardcoded to Blackwell/RTX 5060 or that fails to launch on a non-RT GPU.
- Re-introducing a hard small light cap, or a design MegaLights must tear out and rebuild.
- Silent tier downgrades with no telling the user; fake/stub light types presented as complete.

## 3. Constraints

- **Vulkan 1.3**, current device enables only swapchain + debug-utils. This project adds **no device extensions** (RT extensions arrive in B). Uses core 1.3 compute + SSBO + descriptor indexing already available.
- **Deferred renderer** (`VulkanDeferredRenderer.cpp`); shared `lighting_common.glsl` feeds both the deferred lighting pass and the forward/translucent material pass — both must keep compiling and matching.
- **8GB VRAM** target on the dev card; cluster buffers + light SSBO + LTC LUTs must stay tiny (well under a few MB). Budgets configurable.
- Preserve module boundaries: Scene (components) ↔ RHI (`SceneLight`/`SceneView` interface) ↔ Vulkan backend; no editor-only deps leaking into runtime; Vulkan backend must not depend on the Settings module (quality flows in through the existing `RenderQuality` struct, as SSAO/TAA do).
- Lead (`DarkKnight390`) has extensive uncommitted working-tree changes; all commits stage only this project's files.

## 4. Approaches considered

| | Approach | Verdict |
|---|---|---|
| **1** | **Clustered deferred (froxel grid) + LTC area shading** | **CHOSEN.** Froxel grid culls lights per 3D cluster; LTC for all shapes. Scales to thousands; is exactly the light list MegaLights needs; standard AAA model. Most code, best ceiling, zero throwaway. |
| 2 | Tiled deferred (2D screen tiles) + LTC | Rejected. Simpler but wastes work over large depth ranges and doesn't extend to froxel volumetrics; MegaLights/volumetrics would want the 3D grid anyway. |
| 3 | Keep forward 16-light loop, raise cap + LTC | Rejected. O(pixels × lights); collapses before MegaLights' hundreds of lights. Directly against the end goal. |

User chose **Approach 1** on 2026-11-29.

## 5. Architecture — the how

### 5.1 Light data model (shape-aware)

Extend the light representation end to end with **area-shape** parameters (all default to 0 size → current punctual behavior).

- **`Scene/Components.h` `LightComponent`** (additive fields):
  - `LightType` gains `Rect` → `{ Directional, Point, Spot, Tube, Rect }`.
  - `f32 sourceRadius = 0.0f` — sphere radius for point/spot; tube radius for Tube.
  - `f32 sourceLength` — already exists as `length` (tube emitter length); reuse, rename-comment to "tube/rect length".
  - `f32 rectWidth = 1.0f`, `f32 rectHeight = 1.0f` — Rect dimensions (and barn-door `rectBarnAngleDeg`, `rectBarnLength` left as hooks, optional).
  - (`castShadows` etc. stay; they wire up in Project B.)
- **`RHI/Renderer.h` `SceneLight`** (additive, mirrors the above): `sourceRadius`, `sourceLength`, `rectWidth`, `rectHeight`, plus `type` enum extended to include `4 = Rect`.
- **`EditorScreen::BuildSceneView`** maps the new component fields → `SceneLight` (additive hunk, staged alone).

### 5.2 GPU light buffer: SSBO, variable count

- Replace the fixed `Light lights[16]` **UBO array** with a **storage buffer** (`std430`) of `GpuLight`, sized to the per-tier cap. The scalar `LightingUBO` keeps camera/sun/sky/cascade data; only the light array moves out.
- `GpuLight` (std430, 16-byte aligned) grows to carry shape:
  ```
  vec4 posType;    // xyz pos, w type
  vec4 dirRange;   // xyz dir, w range
  vec4 color;      // rgb color, w intensity
  vec4 spotShape;  // x cosInner, y cosOuter, z falloffExp, w sourceRadius
  vec4 area;       // x sourceLength, y rectWidth, z rectHeight, w flags
  ```
- CPU fill loop (`VulkanDeferredRenderer.cpp` ~2735) writes the SSBO; count is dynamic (no `kMaxLights` clamp beyond the tier cap).

### 5.3 Clustered light culling (two compute passes)

A froxel grid in **view space**, rebuilt on resize/projection change, culled every frame.

- **Grid:** `CLUSTERS_X × CLUSTERS_Y × CLUSTERS_Z`, default **16 × 9 × 24** (tier-scaled: Low 12×7×16, High/Ultra 16×9×24, tunable). Z slices use the standard exponential depth slicing `z_slice = floor(log(z/near) · S)` (Olsson/DOOM-2016 scheme) so near clusters are fine, far ones coarse.
- **Pass 1 — `cluster_build.comp`:** compute each cluster's view-space AABB from the inverse projection. Runs only when the grid/projection changes (cached in an SSBO).
- **Pass 2 — `light_cull.comp`:** per cluster, test every light's bounding volume (sphere for point/spot/tube-as-capsule-bound, OBB/sphere for rect) against the cluster AABB; append indices to a **global light-index SSBO**, and write `(offset,count)` into a **cluster-grid SSBO**. Per-cluster cap default **256** (tier-scaled).
- **Consumption:** `deferred_lighting.frag` computes its cluster from `gl_FragCoord`+depth, reads `(offset,count)`, loops only those lights. Forward/translucent pass uses the same grid (its fragments compute cluster from their own depth).

New buffers (all small): cluster AABBs (`16·9·24·32B ≈ 110 KB`), cluster grid (`~55 KB`), light index list (`clusters·avgPerCluster·4B`, capped). Well within budget.

### 5.4 LTC area shading

- **LUTs:** two 64×64 textures — `ltc_mat` (RGBA32F: inverse-transform matrix terms) and `ltc_amp` (RG32F: magnitude/fresnel term), indexed by `(roughness, NdotV)`. These are standard **reference numerical tables** (Heitz et al. LTC fit), generated by a small offline step or embedded as a binary asset — **not** copied engine code. Shipped under `Engine/Rendering/Vulkan/ltc/` (builder picks generate-at-build vs embed; see §7).
- **`lighting/ltc_common.glsl`** — LTC evaluation primitives:
  - `LTC_Evaluate_Rect(N,V,P, points[4], Minv)` — polygonal rect irradiance (diffuse + specular via the two LUTs).
  - `LTC_Evaluate_Line(N,V,P, p0,p1, radius, Minv)` — linearly-transformed line integral for Tube.
  - `LTC_Evaluate_Sphere(N,V,P, center, radius, Minv)` — sphere/disk for point/spot source radius.
- **`lighting/light_shapes.glsl`** — per-type dispatch: builds the shape geometry from `GpuLight`, applies range windowing + spot cone, calls the right LTC evaluator, returns `front/back` lobes consistent with the existing `LumaLightLobes` contract (so subsurface/clearcoat/foliage shading models still compose).
- **Degeneracy:** radius/length/width → 0 collapses each LTC form to the current punctual GGX result (verified by a parity assertion in §8), guaranteeing no default-scene regression.
- **Fallback (Low tier / LTC off):** representative-point approximation (Karis) instead of LTC — cheaper, still area-aware, selected by tier.

### 5.5 Shader library organization

Reorganize Vulkan shaders into a navigable tree; **no cap on file count**:
```
shaders/
  lighting/
    lighting_common.glsl      (slimmed: BRDF + sun CSM + IBL + dispatch)
    brdf.glsl                 (GGX/Smith/Fresnel extracted)
    light_shapes.glsl         (per-type shape → lobes)
    ltc_common.glsl           (LTC evaluators)
    cluster_lookup.glsl       (froxel → cluster index + light-list iter)
  clustered/
    cluster_build.comp
    light_cull.comp
  ... existing (taa_resolve, ssao, bloom_composite, deferred_lighting, sky_*) ...
```
All new shaders added to the explicit list in `Engine/Rendering/Vulkan/CMakeLists.txt`.

### 5.6 Capability tiers / negotiation

- A **render capability tier** (Low / Medium / High / Ultra) carried on the existing `RenderQuality` struct (where `taa`, `shadows`, `maxCascades` already live) — Vulkan backend stays independent of the Settings module.
- Tier sets: cluster grid dims, per-cluster light cap, global light cap, LTC vs representative-point, (RT flags reserved for B).
- Negotiation: at device init, probe limits (compute invocations, SSBO size, descriptor indexing) and clamp the user-chosen tier down with a **logged, user-visible** notice (`LUMA_USER_*`) — never a silent downgrade.
- `GraphicsSettings` (Settings module) gains the user-facing enum + `ToRenderQuality` mapping (same pattern as the TAA/AA work).

### 5.7 Settings & editor exposure

- **Inspector:** new `LightComponent` fields are reflected (the existing `ComponentReflection` path draws them, as with SSAO/grading). Group area-shape fields; use the asset-picker convention only where a slot picks an asset (none here yet).
- **Project Settings → Graphics:** quality-tier dropdown + overridable advanced group (cluster resolution, light caps, LTC toggle) on the existing Graphics page (`Editor/panels/ProjectSettings/.../GraphicsPages.cpp`).
- **Serialization:** component fields round-trip via the reflection/SerialValue system; add a round-trip test (the explicit test skipped in the postfx project).

## 6. Key risks & decisions

- **Unshadowed area lights look wrong indoors.** Shipping Tube/Rect/point/spot without shadows (Project B's job) means light leaks through walls. *Decision:* acceptable as the explicit A/B boundary — A proves the light math + scalability; B makes them shadowed. Flagged so it's a conscious call, not a surprise. If the user wants *any* shadow before B, the cheapest bridge is reusing the sun CSM path for a single spot — out of scope unless requested.
- **SSBO lights + descriptor change touches the core lighting descriptor set** (same set SSAO/TAA extended). *Mitigation:* additive bindings, gated, default-scene parity test, full build of editor+tests before commit.
- **LTC LUT provenance.** Use self-generated/standard reference tables, never UE source. Builder confirms the generation path is ours.
- **Forward/translucent pass parity.** `lighting_common.glsl` is shared; both passes must read the cluster grid. *Mitigation:* `cluster_lookup.glsl` is include-only and both includers wire the same SSBOs.

## 7. Left to the builder

- Exact froxel Z-slice constant `S` and whether cluster AABBs rebuild per-frame or only on projection change (cache if measurably cheaper).
- LTC LUT delivery: generate-at-configure (small CMake tool) vs embed a committed binary. Either is fine; must be our data.
- Per-cluster light-list storage (global append buffer + atomic counter vs per-cluster fixed stride) — pick by measured occupancy.
- Whether to keep a small UBO fast-path for ≤N lights (micro-opt; only if profiling shows the SSBO indirection matters).
- Precise tier dimension tables (defaults given in §5.3/§5.6 are the starting point).

## 8. Verification plan

- **Unit (host, GPU-free):** cluster index math (froxel ↔ world), exponential Z-slice mapping, light-vs-cluster bound tests, LTC degeneracy (radius→0 collapses to punctual within ε). New tests under `Tests/Rendering/`, tag `[rendering][lighting]`.
- **Build:** editor + tests link clean; validation-clean configure.
- **Default-scene parity:** one small light → frame equivalent to pre-change (feature effectively off at size 0).
- **Visual (user, on the 5060):** place a Tube (expect a long soft streak), a Rect (soft box light), many point lights (expect no perf cliff; cluster debug view optional). User signs off.
- **Serialization round-trip test** for the new light fields.
- Report what was actually run/passed; the 2 known pre-existing unrelated test failures (ComponentRegistry 13v12, ContentBrowser skeletal thumbnail) remain out of scope.
