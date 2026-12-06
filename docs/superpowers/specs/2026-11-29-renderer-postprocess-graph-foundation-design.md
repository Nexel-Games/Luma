# Design — Renderer Post-Process Graph & Cinematic Image-Quality Foundation

**Date:** 2026-11-29
**Status:** Draft, pending user approval
**Owner:** user (lead) · Claude implements
**Program context:** This is **Project 1 of 3** in the "AAA renderer" program the
user directed:
1. **Image-Quality Foundation** (this doc) — post-process graph + TAA + color grading + SSAO.
2. **Luminite** — Luma's real-time global illumination + reflections (Lumen-class). *Future doc.*
3. **Strata** — Luma's virtualized geometry (Nanite-class). *Future doc.*

The foundation is first because it is the smallest of the three, delivers an
immediate, large visual win, and — critically — builds the **temporal
infrastructure (motion vectors + history + reprojection)** that Luminite's noisy
GI/reflection signals require. Building GI before a temporal pipeline means
building it twice.

---

## 1. Intent & why

Luma already ships a competent **deferred PBR renderer** (`VulkanDeferredRenderer.cpp`,
~3,000 lines of raw Vulkan): G-buffer, deferred lighting, HDR with bloom,
histogram auto-exposure/eye-adaptation, ACES/AgX/Reinhard tonemapping, analytic
sky, and compute skylight IBL. What it lacks is the **cinematic image-quality
layer**: the viewport looks flat and "gamey" — aliased, shimmering edges; no
temporal stability; ambient occlusion and color grading declared in data but not
implemented.

The user's goal, in their words: a **crisp, stable, cinematic image** — Unreal-tier
look. Concretely that means temporal anti-aliasing, a proper tone/grade pipeline,
and grounding ambient occlusion, assembled into a **clean, extensible post-process
framework** so every later effect (Luminite's SSR/SSGI, motion blur, DOF) slots in
as a self-contained node rather than more hand-wiring.

A hard constraint the user set: **no dead architecture in the engine, and do not
build new features on top of dead architecture.** This is an explicit AAA-quality
directive — avoid the drift/rot that produces "bug with this, bug with that" years
later. That shapes both the chosen approach and a prerequisite cleanup (Part 0).

## 2. Goals / non-goals / anti-goals

**Goals**
- A small, renderer-native **post-process graph**: named HDR resources, passes that
  declare their reads/writes, automatic image-layout/barrier handling, deterministic
  ordering. Built on the **live raw-Vulkan renderer**, not an abstraction layer.
- **TAA**: sub-pixel camera jitter, a **motion-vector G-buffer target**, a history
  color buffer, and a reprojection + neighborhood-clamp resolve. Designed to be the
  reusable temporal substrate Luminite consumes.
- **Color grading**: wire the already-declared `PostProcessComponent` grading fields
  (saturation, contrast, gamma, tint, temperature) into the composite/tonemap stage.
- **SSAO/GTAO**: a grounding ambient-occlusion node reading depth/normals from the
  G-buffer; wire the already-declared `ssaoEnabled` toggle.
- **Part 0 cleanup**: remove the confirmed dead RenderGraph + command-list RHI +
  UniformBuffer substrate so the new work starts on a live-only base.
- Stays buildable/validation-clean at every step; quality-tier aware (TAA/SSAO
  respect `RenderingSettings`/`QualityTier`).

**Non-goals (explicitly deferred, not part of this project)**
- Global illumination and reflections (Luminite — Project 2). SSR/SSGI nodes are
  *not* built here; the graph is only designed to accept them later.
- Virtualized geometry (Strata — Project 3).
- Temporal upscaling / TSR (reduced-res render + reconstruct). Deferred until after
  Luminite; it wants a mature temporal pipeline first.
- Motion blur, DOF, lens flares, film grain, chromatic aberration (fields exist;
  out of scope — may follow as small nodes once the graph lands).
- Migrating the renderer onto an RHI abstraction (this is rejected — see Approaches).

**Anti-goals (would make this a failure even if it "works")**
- Introducing a second authoritative renderer or render-abstraction path that can
  drift from the real one.
- Leaving the removed dead modules half-deleted, or deleting anything live.
- A TAA that ghosts/smears badly or a grading path that silently no-ops.
- Any silent fallback that hides a broken pass instead of a loud diagnostic.

## 3. Constraints

- **Raw-Vulkan, behind the RHI boundary.** The real renderer is raw Vulkan behind
  the live `RHI::SceneRenderer` interface. The new framework is internal to the
  Vulkan backend; it does not leak Vulkan upward and does not call through the dead
  command-list RHI.
- **Lead-owned tree, in-flight Material Graph work.** All of this lives in
  `Engine/Rendering/**`, where the Material Graph / Shader Compiler work is active.
  Part 0's deletions and any shared-file edits must land when they won't clash with
  an active Material Graph edit; re-verify "dead" against the working tree at removal
  time.
- **G-buffer uses `VkRenderPass`** (not dynamic rendering) for the geometry pass;
  adding a motion-vector attachment extends that render pass + the material G-buffer
  pipelines' color-attachment set.
- **Existing post chain is hand-wired**: GBuffer → deferred lighting (`m_gBuffer.lightAccum`)
  → bloom (down/up/composite) → FXAA (`PointFXAAAt`) → registered with the UI pass.
  The graph must reproduce this exact result before adding nodes (no visual
  regression as the baseline).
- **Shaders**: GLSL under `Engine/Rendering/Vulkan/shaders/`, compiled to SPIR-V.
  New passes add `.frag`/`.comp` there following existing conventions.
- Serialization/editor: new per-effect controls extend the existing
  `PostProcessComponent` (reflected, scene-serialized) and its Inspector UI; keep
  existing scene compatibility (new fields default to current behavior).

## 4. Approaches considered

The renderer has three parallel layers, discovered during recon:
1. **Live:** `VulkanDeferredRenderer.cpp` (raw Vulkan) behind `RHI::SceneRenderer`.
   This is what draws. Keeps `RHI/Renderer.h`, `MeshData.h`, `MaterialGpuDesc.h`,
   `DebugDraw.h` (all consumed by renderer/editor/MaterialBridge).
2. **Dormant:** a command-list RHI abstraction (`RHICommandList/Resources/Pipeline/
   Context/BoundShaderState/Shader/Types`, `RHI.cpp`) with Vulkan impls under
   `Vulkan/src/Vulkan/RHI/*` — **consumed by nothing live.**
3. **Dead:** `Engine/Rendering/RenderGraph/` (built on layer 2) and
   `Engine/Rendering/UniformBuffer/` — **used by nothing.**

**A — Focused TAA on the existing hand-wired chain (no framework).**
Add jitter/motion-vectors/history/resolve + grading directly into the current
hand-wired sequence. Smallest, but adds more bespoke plumbing and doesn't give the
clean "effects are nodes" base the program needs. *Rejected: short-term only;
Luminite would still face a hand-wired chain.*

**B2 — Adopt/revive the dormant RHI + RenderGraph (layers 2+3).**
Route the real renderer through `RHICommandList` and the existing RenderGraph.
*Rejected:* builds new features on dead architecture (violates the user's directive),
creates/entrenches a second renderer path that can drift, and is a large migration
of the lead-owned file in direct conflict with in-flight Material Graph work. Highest
risk, premature.

**B1 — Renderer-native post-process graph (CHOSEN).**
Build a *small, purpose-built* post-process framework on the live raw-Vulkan
renderer's own primitives: named HDR targets, passes declaring reads/writes,
automatic barriers, deterministic order. TAA/grading/SSAO are its first nodes;
Luminite's effects become later nodes. One authoritative renderer, no dormant layer
revived. Paired with **Part 0** removing the dead layers 2+3 so nothing is built
beside dead code.

**C — Temporal upscaler (TSR) now.** *Rejected/deferred:* overkill before GI exists.

**Chosen: B1 + Part 0 cleanup.** It is the only option that satisfies both the
visual goal and the "no dead architecture / one authoritative implementation"
directive, while avoiding collision with the live Material Graph work.

## 5. The design (decided)

### Part 0 — Remove dead architecture (prerequisite, independently committable)
Delete, after re-verifying zero live references against the working tree at removal
time and confirming the CMake targets are referenced by nothing live:
- `Engine/Rendering/RenderGraph/` (whole module) + its CMake target/link.
- Command-list RHI: `Engine/Rendering/RHI/include/Luma/RHI/{RHICommandList,RHIResources,
  RHIPipeline,RHIContext,RHIBoundShaderState,RHIShader,RHITypes,RHI}.h`,
  `Engine/Rendering/RHI/src/RHI.cpp`, and `Engine/Rendering/Vulkan/src/Vulkan/RHI/*`
  (+ `Vulkan/include/Luma/RHI/VulkanRHIDevice.h`) + CMake.
- `Engine/Rendering/UniformBuffer/` (whole module) + CMake.
**Keep:** `RHI/Renderer.h` (`SceneRenderer`), `MeshData.h`, `MaterialGpuDesc.h`,
`DebugDraw.h` + `DebugDraw.cpp` — these are the live interface.
**DoD:** engine configures, builds, and runs identically (validation-clean) with the
dead modules gone; `git` shows only deletions + CMake edits; the running editor renders
the same frame as before.

### 5.1a — Per-view temporal state (shared-renderer constraint)
One `VulkanDeferredRenderer` instance renders **several views per frame** against a
single set of G-buffer/lighting/bloom resources: the main viewport, plus
`SetSnapshotTarget`-keyed camera/canvas previews, plus two `MaterialPreview`
instances that share the renderer. TAA's jitter, color history, motion vectors, and
previous view-proj are **per-view and persistent**; a single shared history buffer
would let these same-frame renders clobber each other → ghosting/flicker.

**Decision:** TAA, the motion-vector attachment, and history buffers run for the
**main viewport only**. Snapshot/preview/thumbnail and MaterialPreview renders use
the **non-temporal path** (no jitter, FXAA or no AA) — they are static or
small/transient and gain nothing from TAA. Temporal state (history ping-pong +
prev view-proj) is keyed by render target/resolution so it survives frame-to-frame
for the main view and is simply absent for the others. This keeps new persistent-
resource machinery minimal: the graph owns one main-view temporal set, not one per
preview.

### Part 1 — Post-process graph + foundation nodes
1. **Post-process graph (native).** A lightweight structure inside the Vulkan backend:
   a registry of named HDR resources (views/formats/sizes) and ordered passes, each
   declaring input views + output target; the framework inserts the correct image
   barriers/layout transitions and binds inputs. It reproduces the existing
   GBuffer→lighting→bloom→FXAA→UI result first (baseline parity), then hosts new nodes.
   Keeps the current HDR formats (the renderer is **single-sample — no MSAA**, so there
   is no TAA-vs-MSAA conflict) and the UI-pass handoff (`PointFXAAAt` becomes
   "final node registers its output with the UI pass").
2. **TAA node.** *(Main-viewport path only — see §5.1a.)*
   - **Jitter (renderer-internal):** the Vulkan backend applies a per-frame sub-pixel
     offset (Halton(2,3)) to the *received* projection matrix itself, tracks the previous
     view-proj per view internally, and un-jitters when computing velocity. Jitter does
     **not** leak to the editor/interface; `DeferredSceneView.prevViewProj` (today
     hard-set to the current matrix) becomes a real backend-maintained previous matrix.
   - **Motion vectors:** add an RG16F velocity attachment to the G-buffer pass;
     material G-buffer pipelines write `clip_prev − clip_curr` screen-space motion
     (static geometry from camera motion; dynamic/skinned geometry from previous-frame
     transforms where available, else camera-only with a documented limitation).
   - **Resolve:** a node sampling current color, reprojected history (via motion
     vectors), depth, and velocity; neighborhood min/max color clamping + optional
     variance clipping to suppress ghosting; history written to a ping-pong HDR buffer.
     Runs on the lit HDR result *before* tonemap. FXAA retained as a fallback AA mode.
   - `AntiAliasing` enum (`Settings/GraphicsSettings.h`) gains `TAA`; selectable per
     `QualityTier`.
3. **Color grading.** Implement the declared `PostProcessComponent` grading fields in
   the composite/tonemap shader stage (white-balance temperature/tint → saturation →
   contrast → gamma → tint), applied in the correct scene-referred→display order
   relative to exposure and tonemap. Gated by `colorGradingEnabled`.
4. **SSAO/GTAO node.** A depth+normal AO pass (GTAO-style horizon AO preferred; SSAO
   acceptable) producing an AO texture that modulates ambient/indirect in the lighting
   composite; wire `ssaoEnabled` + radius/intensity controls; `QualityTier`-scaled
   sample counts.
5. **Editor/serialization + param plumbing.** The grading/SSAO fields exist on
   `PostProcessComponent` (`Scene/Components.h`) but are **not yet carried into the
   renderer's `PostProcessParams`** (`RHI/Renderer.h`) — plumbing them through is
   expected work, not a gap. Extend `PostProcessComponent` + its Inspector with the
   new controls (TAA on/off + strength, SSAO params; grading fields already exist);
   reflected and scene-serialized; defaults preserve current look.

### Verification (evidence required per AGENTS.md)
- Build + validation-clean after Part 0 and after each node.
- Focused tests where unit-testable (jitter sequence, motion-vector math, grading
  math); baseline-parity check: graph reproduces the pre-refactor frame before new nodes.
- **Visual sign-off:** TAA anti-ghosting, SSAO grounding, and grading response are not
  unit-testable and need iterative visual judgement. Each is implemented to a defensible
  default, then handed to the **user for viewport sign-off/tuning**. Claude attempts an
  editor-run screenshot capture to self-check, but the user's eyeball is the completion
  bar for these three.
- Report what was actually run/passed; no success claim without evidence.

## 6. Left to the builder
- Exact post-process-graph API shape (how passes/resources are declared and
  registered) — design it to the renderer's existing patterns; keep it minimal.
- Precise motion-vector encoding/format and the skinned/dynamic-geometry velocity
  path (camera-only is an acceptable documented first cut if per-object previous
  transforms aren't yet plumbed).
- TAA clamp/clip specifics (variance vs min-max), history format, and anti-ghosting
  tuning.
- GTAO vs SSAO choice and sample/quality mapping to `QualityTier`.
- Whether Part 0 lands as one commit or a few (per-module) — builder's call, kept
  independently revertible.

## 7. Resolved decisions (calls made — check these while reading)
*No blocking questions remain. Resolved in conversation or by the builder-check review:*
- **Approach:** delegated to Claude → **B1 + Part 0** dead-architecture removal.
- **SSAO:** folded into the foundation.
- **Hardware / ray tracing:** deferred to the Luminite (Project 2) design doc.
- **Per-view TAA (§5.1a):** TAA/motion-vectors/history run **main-viewport only**;
  previews/snapshots/thumbnails use the non-temporal path. *(Claude's call.)*
- **Jitter ownership (§5, node 2):** **renderer-internal**, not editor-side; no
  interface churn. *(Claude's call — fixes a contradiction in the first draft.)*
- **Visual sign-off:** the three perceptual effects are built to defensible defaults
  then tuned/approved by the user in the viewport. *(Claude's call.)*
- **No MSAA:** renderer is single-sample; no TAA-vs-MSAA conflict.
