# Renderer Post-Process Graph & Image-Quality Foundation — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Remove the dead renderer substrate, then give the live Vulkan renderer a small native post-process graph whose first nodes deliver TAA, color grading, and SSAO — the crisp, stable, cinematic image layer.

**Architecture:** A lightweight post-process graph *internal to the raw-Vulkan backend* (not the dormant RHI/RenderGraph). Nodes declare named HDR resource reads/writes; the graph orders them and inserts barriers. TAA jitter and previous-view-proj are renderer-internal (built from `SceneView`'s view + fov/near/far); temporal state is main-viewport-only. Grading/SSAO fields are plumbed `PostProcessComponent → PostProcessParams → shader`.

**Tech Stack:** C++20, Vulkan 1.3 (dynamic rendering + `VkRenderPass` G-buffer), GLSL→SPIR-V, Catch2 v3, CMake/Ninja/MSVC.

**Spec:** [docs/superpowers/specs/2026-11-29-renderer-postprocess-graph-foundation-design.md](../specs/2026-11-29-renderer-postprocess-graph-foundation-design.md)

## Global Constraints

- Framework is **internal to the Vulkan backend**; it does **not** leak Vulkan upward and does **not** use the (removed) command-list RHI. Stays behind the live `RHI::SceneRenderer` interface.
- **One authoritative renderer.** No second render path; no dead architecture left in tree.
- Renderer is **single-sample — no MSAA**.
- **TAA, motion-vector attachment, and history buffers run for the main viewport only.** Snapshot/preview/thumbnail and `MaterialPreview` renders use the non-temporal path.
- **Jitter renderer-internal**, Halton(2,3) sub-pixel; backend tracks previous view-proj per main view; velocity computed un-jittered.
- New `PostProcessComponent`/`PostProcessParams` fields **default to current behavior**; existing scenes load unchanged.
- Validation-clean at every step; effects **QualityTier-aware**; **no silent fallback** — loud `LUMA_LOG_ERROR` diagnostics.
- Lead-owned tree (`Engine/Rendering/**`): re-verify "dead" against the working tree at removal time; land shared-file edits when they won't clash with an active Material Graph edit.
- Build: `Scripts/_env.bat cmake --preset msvc`; `Scripts/_env.bat cmake --build build --config Development --target LumaTests`; tests: `build/bin/Development/LumaTests.exe "<tags>"`.

## Review Focus

- **Window resize mid-session:** history + motion + AO buffers must recreate and history reset — no ghost/garbage on the first post-resize frame. → Task 5.
- **Preview/snapshot render in the same frame as the main viewport:** must not read or perturb main-view temporal state. → Task 5.
- **Camera cut / teleport (large motion):** reprojection misses → history must be clamped/rejected, not smeared. → Task 5.
- **Every new effect toggled off (TAA/SSAO/grading):** output must byte-for-perceptually equal the pre-feature image, at no added cost. → Tasks 5, 6, 7.
- **Scene saved by an older build (new fields absent):** load defaults to the current look. → Task 8.

---

### Task 1: Remove dead architecture (Part 0)

**Files:**
- Delete: `Engine/Rendering/RenderGraph/` (whole module)
- Delete: `Engine/Rendering/RHI/include/Luma/RHI/{RHICommandList,RHIResources,RHIPipeline,RHIContext,RHIBoundShaderState,RHIShader,RHITypes,RHI}.h`, `Engine/Rendering/RHI/src/RHI.cpp`
- Delete: `Engine/Rendering/Vulkan/src/Vulkan/RHI/*`, `Engine/Rendering/Vulkan/include/Luma/RHI/VulkanRHIDevice.h`
- Delete: `Engine/Rendering/UniformBuffer/` (whole module)
- Modify: `CMakeLists.txt`, `Engine/Rendering/Vulkan/CMakeLists.txt`, `Engine/Rendering/RHI/CMakeLists.txt`, and any `add_subdirectory`/link referencing the removed targets
- **Keep (do not touch):** `RHI/Renderer.h`, `RHI/MeshData.h`, `RHI/MaterialGpuDesc.h`, `RHI/DebugDraw.h`, `RHI/src/DebugDraw.cpp`

**Interfaces:**
- Consumes: nothing.
- Produces: a clean tree; no symbol consumed by later tasks.

- [ ] **Step 1: Re-verify dead** — for each deletion target, confirm zero live references in the current working tree.

Run: `grep -rln "RHICommandList\|RHIResources\|RHIPipeline\|RHIContext\|RHIBoundShaderState\|RenderGraph\|Luma/UniformBuffer" Engine Editor Runtime Plugins Tests --include=*.cpp --include=*.h --include=CMakeLists.txt`
Expected: only files inside the deletion set above. Any hit outside it → stop, reassess that file before deleting.

- [ ] **Step 2: Delete the modules/files** listed above.
- [ ] **Step 3: Update CMake** — remove the deleted `add_subdirectory`, targets, and `target_link_libraries` entries. Grep for the removed target names (`LumaRenderGraph`, `LumaUniformBuffer`, any `VulkanRHI*`) and strip them.
- [ ] **Step 4: Configure + build** — `Scripts/_env.bat cmake --preset msvc` then build the editor + `LumaTests`.
Expected: configures and builds clean (no missing-target / unresolved-symbol errors).
- [ ] **Step 5: Run parity** — launch the editor, open the existing scene, confirm it renders the same frame and is validation-clean.
- [ ] **Step 6: Commit** (deletions + CMake only).

```bash
git add -A && git commit -m "refactor(render): remove dead RenderGraph/command-list RHI/UniformBuffer substrate"
```

---

### Task 2: Post-process graph scaffold + baseline parity

Introduce the native graph and port the *existing* bloom/FXAA/composite chain onto it with identical output. The ordering/barrier logic is pure and unit-tested; the Vulkan execution is verified by build + parity.

**Files:**
- Create: `Engine/Rendering/Vulkan/src/Vulkan/PostProcess/PostProcessGraph.{h,cpp}`
- Modify: `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp` (replace the hand-wired bloom→FXAA→`PointFXAAAt` sequence with graph registration/execution)
- Create test: `Tests/Rendering/PostProcessGraphTests.cpp`; Modify: `Tests/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `struct PostFxResourceDesc { std::string name; VkFormat format; u32 width, height; };`
  - `class PostProcessGraph` with:
    - `void RegisterResource(const PostFxResourceDesc&);`
    - `void AddPass(std::string name, std::vector<std::string> reads, std::vector<std::string> writes, std::function<void(VkCommandBuffer, PostFxResources&)> exec);`
    - `std::vector<std::string> ResolveOrder() const;` — topological order by read/write deps (pure; unit-tested).
    - `std::vector<ResourceBarrier> PlanBarriers() const;` where `struct ResourceBarrier { std::string resource; VkImageLayout from, to; u32 passIndex; };` (pure; unit-tested).
    - `void Execute(VkCommandBuffer, PostFxResources&);`
- Consumes: Task 1's clean tree.

- [ ] **Step 1: Write failing tests** in `PostProcessGraphTests.cpp`, tag `[rendering][postfx]`:
  - `TEST_CASE("Graph orders a producer before its consumer", "[rendering][postfx]")` — add pass A writes "x", pass B reads "x"; `ResolveOrder()` returns `{A,B}` regardless of insertion order.
  - `TEST_CASE("Graph plans a read-after-write layout transition", "[rendering][postfx]")` — the resource written by A then read by B yields one barrier `COLOR_ATTACHMENT_OPTIMAL → SHADER_READ_ONLY_OPTIMAL` at B's index.
  - `TEST_CASE("Graph rejects a cycle with a diagnostic", "[rendering][postfx]")` — A reads B's output and B reads A's output → `ResolveOrder()` reports an error (empty + error string), not a hang.
- [ ] **Step 2: Run tests — verify they fail.** `build/bin/Development/LumaTests.exe "[rendering][postfx]"` → FAIL (undefined).
- [ ] **Step 3: Implement `PostProcessGraph`** (ordering = Kahn topological sort over read/write deps; barriers from last-writer state per resource). Execution binds declared read views as sampled inputs and the write as the render target.
- [ ] **Step 4: Run tests — verify they pass.**
- [ ] **Step 5: Port the existing chain** — register `lightAccum`, bloom mips, `bloomComposite`, `fxaa` as resources; add the current bloom-downsample/upsample/composite and FXAA passes as graph passes; the final pass registers its output with the UI pass (replacing `PointFXAAAt`). Delete the superseded hand-wired create/point plumbing.
- [ ] **Step 6: Build + baseline parity** — build editor; open the scene; confirm the frame is **visually identical** to pre-Task-2 and validation-clean. (Capture a before/after screenshot.)
- [ ] **Step 7: Commit.**

```bash
git add -A && git commit -m "refactor(render): native post-process graph; port bloom+FXAA chain (parity)"
```

---

### Task 3: Camera jitter (Halton) — renderer-internal

**Files:**
- Create: `Engine/Rendering/Vulkan/src/Vulkan/PostProcess/TemporalJitter.{h,cpp}`
- Create test: `Tests/Rendering/TemporalJitterTests.cpp`; Modify: `Tests/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `f32 Halton(u32 index, u32 base);`
  - `Math::Vec2 JitterOffsetPixels(u64 frameIndex);` — Halton(2,3)-based, centered in [-0.5,0.5] px, period 8.
  - `Math::Mat4 ApplyJitter(const Math::Mat4& proj, Math::Vec2 offsetPixels, u32 width, u32 height);` — adds the sub-pixel NDC offset to the projection.
- Consumes: `Math::Mat4`, `Math::Vec2` (`Engine/Math`).

- [ ] **Step 1: Write failing tests** `[rendering][postfx]`:
  - `TEST_CASE("Halton base 2/3 matches known values")` — `Halton(1,2)==0.5`, `Halton(2,2)==0.25`, `Halton(1,3)` ≈ `0.3333` (epsilon).
  - `TEST_CASE("Jitter offset is sub-pixel and periodic")` — every offset in [-0.5,0.5]; `JitterOffsetPixels(n) == JitterOffsetPixels(n+8)`.
  - `TEST_CASE("ApplyJitter shifts projection by the NDC equivalent")` — `ApplyJitter` with offset (0.5px, 0) on a WxH target changes `proj.m[2][0]` by `2*0.5/W` (±epsilon) and leaves other columns intact.
- [ ] **Step 2: Run — verify fail.**
- [ ] **Step 3: Implement** `Halton`, `JitterOffsetPixels`, `ApplyJitter`.
- [ ] **Step 4: Run — verify pass.**
- [ ] **Step 5: Commit.** `git commit -m "feat(render): Halton temporal jitter math"`

---

### Task 4: Motion-vector G-buffer attachment + velocity

**Files:**
- Modify: `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp` (G-buffer: add RG16F velocity attachment; `CreateRenderPass`/`CreateGBuffer`; build+jitter projection from `SceneView`, track previous view-proj for the main view)
- Modify: `Engine/Rendering/Vulkan/shaders/material_gbuffer.frag` + `material_template.vert` (output screen-space velocity)
- Create: `Engine/Rendering/Vulkan/src/Vulkan/PostProcess/Velocity.{h,cpp}` (pure reprojection math shared by test + reference)
- Create test: `Tests/Rendering/VelocityTests.cpp`; Modify `Tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 3 (`ApplyJitter`, `JitterOffsetPixels`).
- Produces:
  - `Math::Vec2 ScreenVelocity(const Math::Vec4& worldPos, const Math::Mat4& curViewProjNoJitter, const Math::Mat4& prevViewProjNoJitter);` — returns prev−cur screen UV delta.
  - G-buffer resource `"velocity"` (RG16F) available to the graph.
  - Backend-maintained `m_prevMainViewProj` (un-jittered), updated once per main-view frame.

- [ ] **Step 1: Write failing tests** `[rendering][postfx]`:
  - `TEST_CASE("Static point under camera pan has non-zero opposite velocity")` — cur vs prev view-proj differing by a pan yields a velocity opposite the pan direction.
  - `TEST_CASE("Static point, static camera has zero velocity")` — cur==prev → `ScreenVelocity` ≈ (0,0).
- [ ] **Step 2: Run — verify fail.**
- [ ] **Step 3: Implement `ScreenVelocity`;** wire the RG16F attachment, shader velocity output (using cur/prev un-jittered view-proj passed via frame UBO), and backend prev-matrix tracking (main view only; previews skip the attachment write / clear to 0).
- [ ] **Step 4: Run unit tests — verify pass;** build editor — verify validation-clean and no regression (velocity unused yet).
- [ ] **Step 5: Commit.** `git commit -m "feat(render): motion-vector G-buffer target + velocity"`

---

### Task 5: TAA resolve node (main-viewport only)

**Files:**
- Create: `Engine/Rendering/Vulkan/shaders/taa_resolve.frag`
- Create: `Engine/Rendering/Vulkan/src/Vulkan/PostProcess/TaaResolve.{h,cpp}` (history ping-pong + reprojection pass; pure clamp math in header for test)
- Modify: `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp` (register the TAA node before tonemap for the main view; recreate history on resize; gate off for previews)
- Modify: `Engine/Rendering/Settings/include/Luma/Graphics/GraphicsSettings.h` (`enum class AntiAliasing { None, FXAA, TAA };`)
- Create test: `Tests/Rendering/TaaClampTests.cpp`; Modify `Tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 2 graph, Task 4 `"velocity"` + depth, Task 3 jitter.
- Produces: resource `"taaOutput"` (HDR) consumed by the tonemap/composite node; `ClipHistoryToNeighborhood` (below).

- [ ] **Step 1: Write failing tests** `[rendering][postfx]`:
  - `TEST_CASE("History inside the neighborhood AABB is unchanged")` — `ClipHistoryToNeighborhood(history, boxMin, boxMax)` returns history when it is within the box.
  - `TEST_CASE("History outside the AABB is clipped onto the box")` — a far-off history color is pulled to the box boundary (each channel within [min,max]).
  - **Review-focus test** `TEST_CASE("TAA disabled yields the input color")` — the resolve reference with `taaEnabled=false`/no history returns the current color unchanged (confirms off == pre-feature).
- [ ] **Step 2: Run — verify fail.**
- [ ] **Step 3: Implement** `ClipHistoryToNeighborhood` (AABB clip in color space) + the GLSL `taa_resolve.frag` (sample current, reproject history via velocity, neighborhood min/max clamp, blend ~0.9 history; reject history on resize/first frame and when the reprojected UV is off-screen — the camera-cut case). Register as a main-view-only node; previews keep FXAA/none. Recreate history + velocity buffers in the resize path.
- [ ] **Step 4: Run unit tests — verify pass.**
- [ ] **Step 5: Visual verification** — build editor; set AA=TAA; confirm the checkerboard/edges in the user's scene are **stable (no shimmer)** under camera motion, no ghosting on moving objects, and previews/thumbnails are unchanged. Resize the window mid-motion → no ghost on the first frame. **Hand to user for sign-off/tuning.**
- [ ] **Step 6: Commit.** `git commit -m "feat(render): TAA resolve (main-viewport temporal AA)"`

---

### Task 6: Color grading

**Files:**
- Modify: `Engine/Rendering/RHI/include/Luma/RHI/Renderer.h` (extend `PostProcessParams`)
- Modify: `Engine/Rendering/Vulkan/shaders/bloom_composite.frag` (apply grading after exposure, in scene-referred→display order)
- Modify: the `PostProcessComponent → PostProcessParams` mapping site (editor/bridge that fills `SceneView.postProcess`)
- Create: `Engine/Rendering/Vulkan/src/Vulkan/PostProcess/ColorGrade.h` (pure reference used by the shader + test)
- Create test: `Tests/Rendering/ColorGradeTests.cpp`; Modify `Tests/CMakeLists.txt`

**Interfaces:**
- Produces (add to `PostProcessParams`): `bool colorGradingEnabled=false; f32 saturation=1; f32 contrast=1; f32 gamma=2.2f; Math::Vec3 tint{1,1,1}; f32 temperature=0; f32 tintStrength=0;`
  - `Math::Vec3 ApplyColorGrade(Math::Vec3 linear, const GradeParams&);` (reference impl matching the shader).
- Consumes: `PostProcessComponent` fields (already in `Scene/Components.h`).

- [ ] **Step 1: Write failing tests** `[rendering][postfx]`:
  - `TEST_CASE("Grading identity returns the input")` — default params leave color unchanged.
  - `TEST_CASE("Saturation 0 yields luminance grey")` — `saturation=0` returns a grey of equal luminance.
  - **Review-focus test** `TEST_CASE("colorGradingEnabled=false bypasses grading")` — disabled returns the input even with non-default params.
- [ ] **Step 2: Run — verify fail.**
- [ ] **Step 3: Implement** `ApplyColorGrade`; mirror it in `bloom_composite.frag`; extend `PostProcessParams`; plumb `PostProcessComponent → PostProcessParams`.
- [ ] **Step 4: Run unit tests — verify pass;** build editor.
- [ ] **Step 5: Visual verification** — adjust grading in the Inspector; confirm temperature/saturation/contrast respond correctly. **User sign-off.**
- [ ] **Step 6: Commit.** `git commit -m "feat(render): color grading in the post chain"`

---

### Task 7: SSAO/GTAO node

**Files:**
- Create: `Engine/Rendering/Vulkan/shaders/ssao.frag` (GTAO-style horizon AO preferred)
- Modify: `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp` (AO pass between G-buffer and lighting; register `"ssao"` resource)
- Modify: `Engine/Rendering/Vulkan/shaders/lighting_common.glsl` (multiply ambient/indirect by SSAO, combined with material AO at lines ~374-398)
- Modify: `Engine/Rendering/RHI/include/Luma/RHI/Renderer.h` (`PostProcessParams`: `bool ssaoEnabled=false; f32 ssaoRadius; f32 ssaoIntensity;`) + the component mapping
- Create test: `Tests/Rendering/SsaoTests.cpp`; Modify `Tests/CMakeLists.txt`

**Interfaces:**
- Consumes: G-buffer depth + normals; `QualityTier` (`RenderingSettings`).
- Produces: resource `"ssao"` (R8) sampled in the lighting composite; `u32 SsaoSampleCount(QualityTier);`

- [ ] **Step 1: Write failing tests** `[rendering][postfx]`:
  - `TEST_CASE("SSAO sample count scales with quality tier")` — `SsaoSampleCount(Low) < SsaoSampleCount(Epic)`, all > 0.
  - **Review-focus test** `TEST_CASE("ssaoEnabled=false leaves ambient unmodulated")` — the combine helper returns the un-occluded ambient when disabled.
- [ ] **Step 2: Run — verify fail.**
- [ ] **Step 3: Implement** `SsaoSampleCount`, the SSAO pass + shader, and the lighting-composite modulation (combine with material AO). Gate by `ssaoEnabled`.
- [ ] **Step 4: Run unit tests — verify pass;** build editor — validation-clean.
- [ ] **Step 5: Visual verification** — enable SSAO; confirm contact shadows/grounding appear (character feet, cube seams) without haloing. **User sign-off.**
- [ ] **Step 6: Commit.** `git commit -m "feat(render): SSAO/GTAO ambient occlusion node"`

---

### Task 8: Editor/Inspector controls + serialization

**Files:**
- Modify: `Engine/Scene/include/Luma/Scene/Components.h` (ensure `PostProcessComponent` has TAA + SSAO fields matching the params) + its reflection registration
- Modify: the Inspector panel that draws `PostProcessComponent` (`Editor/panels/Inspector/**`) — add TAA on/off + strength, SSAO radius/intensity controls; AA mode selector incl. TAA
- Modify/Use test: `Tests/Scene/` serialization test for `PostProcessComponent`

**Interfaces:**
- Consumes: fields from Tasks 5–7.
- Produces: editor controls + serialized fields.

- [ ] **Step 1: Write failing test** (follow existing `Tests/Scene` serialization pattern), tag `[scene][serialization]`:
  - `TEST_CASE("PostProcessComponent round-trips TAA/SSAO/grading fields")` — set non-default TAA/SSAO/grading values, serialize, deserialize, assert equal.
  - **Review-focus test** `TEST_CASE("PostProcessComponent loads older JSON without the new fields")` — deserialize a JSON object missing the new keys → fields take their current-behavior defaults.
- [ ] **Step 2: Run — verify fail.**
- [ ] **Step 3: Implement** reflected fields + Inspector controls; ensure defaults preserve the current look.
- [ ] **Step 4: Run tests — verify pass;** build editor; confirm the controls drive the effects live.
- [ ] **Step 5: Commit.** `git commit -m "feat(editor): post-process controls (TAA/SSAO/grading) + serialization"`

---

## Notes for the executor
- After the full branch, run the broader renderer/scene suites and the editor once more for an end-to-end validation-clean pass; capture before/after screenshots of the user's scene for the three perceptual effects.
- Tasks 2–8 touch `VulkanDeferredRenderer.cpp` and shaders (lead-owned); coordinate landing with any active Material Graph edits per the Global Constraints.
