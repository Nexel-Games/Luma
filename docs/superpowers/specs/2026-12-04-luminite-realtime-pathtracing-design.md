# Luminite — Real-Time Path-Traced GI, Reflections & Lighting (Design)

Date: 2026-12-04
Status: **Draft — awaiting approval**
Feature: `Luminite` (renamed from `Lumenite`)
Target: Lumen-class and beyond, real-time, on RTX / hardware ray-tracing GPUs.

---

## 1. Intent & why

Make the engine's dynamic global-illumination feature produce a real-time,
path-traced look — GI, reflections and many-light direct lighting — that runs at
playable frame rates on RTX hardware and visibly exceeds Unreal's Lumen in image
quality. The current feature ("Lumenite") already has a working NVIDIA RTXGI-DDGI
radiance-probe backend; it is low-frequency (probe-interpolated) and lacks the
per-pixel, denoised ray-traced layer that modern engines use. This project adds
that layer, and renames the feature to **Luminite**.

Driving requirement from the user: **everything fully functional — no demos, no
placeholders, no disabled features.** Where a proven open-source SDK exists, vendor
it rather than hand-roll, for both a development boost and correctness.

## 2. Goals

- **Hybrid real-time path tracer (Approach B):** keep RTXGI-DDGI as the cheap
  infinite-bounce radiance *cache*; add a per-pixel hardware-RT layer sampled from
  the deferred GBuffer:
  - one **final-gather GI ray/pixel** whose bounce terminates into the DDGI cache
    (many bounces cheaply + high-frequency contact detail);
  - one **reflection ray/pixel** (rough + mirror), sampling the cache for its own
    indirect term;
  - **ReSTIR direct lighting** for many analytic lights + **RT shadows**.
- **Denoise** the noisy 1-spp signals with NVIDIA **NRD** (ReBLUR/ReLAX for
  diffuse+specular, SIGMA for shadows), plus temporal accumulation driven by the
  existing motion-vector pass.
- **Capability-gated fallback:** on non-RT GPUs, the existing software / DDGI /
  screen-space paths remain fully working and selectable.
- **Rename** `Lumenite` → `Luminite` across code, shaders, build targets and docs,
  **preserving read-compatibility** for existing `.luma` projects/scenes.
- **Architecture that can grow toward Approach C** (full per-pixel path tracer)
  without a rewrite.

## 3. Non-goals

- An offline / reference / progressive-only path tracer (UE-style). This is a
  real-time pipeline; a reference accumulation mode may be added later but is not
  in scope.
- Replacing or removing DDGI — it stays as the radiance cache.
- Mobile / non-Vulkan backends.
- Breaking on-disk `.luma` project or scene compatibility.
- Rewriting the deferred renderer, material system or GBuffer layout beyond the
  additions these passes require.

## 4. Anti-goals (what makes this a failure even if it "runs")

- Any feature shipped as a stub, hardcoded result, or visually-faked approximation
  presented as the real thing.
- Disabling Vulkan validation or RTXGI/NRD diagnostics to hide errors.
- Claiming a performance or quality result without a measured capture on the RTX GPU.
- Regressing the non-RT fallback or existing editor/serialization behavior.

## 5. Constraints (verified against the repo)

- Vulkan 1.3; deferred renderer in `Engine/Rendering/Vulkan`. GBuffer today exposes
  `albedo`, `normal`, `material` (roughness/metallic), `depth`, `lightAccum`,
  `sceneColor`, `ppInput`.
- Motion vectors / TAA already exist (`src/Vulkan/PostProcess/Velocity.{h,cpp}`,
  `shaders/taa_resolve.frag`) — reused as NRD's motion input (format to be verified
  and adapted during implementation).
- RTXGI-DDGI already vendored at `ThirdParty/RTXGI-DDGI`; its C++ runtime is driven
  from `VulkanLumeniteHardware` with engine-authored **GLSL** probe shaders
  (`shaders/lumenite_gi.rgen/.rchit/.rmiss`, `lumenite_ddgi_extract.comp`). New
  per-pixel RT shaders follow the same GLSL pattern.
- 2 frames in flight. Lighting descriptor set currently uses binding 16 for the
  Luminite probe SSBO; new passes get their own sets/targets.
- Settings plumb `LumeniteParams` (RHI `Renderer.h`) ← `LumeniteRenderData`
  (`LumeniteSystem`) ← `LumeniteSettingsComponent` (reflected/serialized) ← Inspector.
- Build: CMake + MSVC (see `[[luma-engine-build]]` memory / repo). Modular layout:
  each feature its own module + API.
- Roadmap item (`docs/ReleaseAudit/PUBLIC_BETA_ROADMAP.md`) for Luminite must be
  updated; `.agent/STATUS-LUMENITE.md` (→ `STATUS-LUMINITE.md`) reconciled.

## 6. Approaches considered

- **A — Finish & polish DDGI only.** Lowest risk; ceiling is soft probe GI that
  does not read as beating Lumen. Rejected as the target.
- **B — Hybrid: DDGI cache + per-pixel denoised RT layer (chosen).** Matches/beats
  Lumen while staying real-time; builds on the working DDGI backend; proven SDKs
  cover the hard parts (denoising, ReSTIR).
- **C — Full per-pixel path tracer, no cache.** Highest ceiling, hardest to hold at
  60 fps, riskiest to stabilize. Treated as a later evolution of B, not the start.

**Chosen: B**, structured so C is reachable.

## 7. Third-party SDKs to vendor (user-authorized)

Cloned into `ThirdParty/`, built from source, source reviewed before use. All are
NVIDIA source-available RTX SDKs with permissive licenses; license + distribution
obligations to be recorded for the roadmap's third-party-license task.

| SDK | Role | Integration note |
|-----|------|------------------|
| **RTXGI-DDGI** (already vendored) | Infinite-bounce radiance cache | Already wired via `VulkanLumeniteHardware`; keep/extend. |
| **NRD** (NVIDIA Real-Time Denoisers) | Denoise diffuse GI, specular reflections, shadows | C++ lib; ReBLUR/ReLAX + SIGMA; Vulkan supported; fed GBuffer + motion + noisy radiance. Highest-value vendor. |
| **RTXDI** (ReSTIR DI) | Many-light direct lighting + RT shadows | Ships HLSL; compiled to SPIR-V via DXC and loaded as Vulkan modules. Heaviest integration. |

**Fallback stance (not a placeholder):** if RTXDI's HLSL/Vulkan integration proves
incompatible with the pipeline within a bounded spike, we implement a *complete*
native GLSL ReSTIR DI (RIS + temporal + spatial reservoir reuse) instead — a full
working implementation, decided before any ReSTIR code lands, documented here at that
point. NRD and RTXGI are vendored regardless.

## 8. The pipeline (decided design)

Per frame, after the GBuffer pass and before deferred lighting composite:

1. **Primary surface** from GBuffer (no primary rays; deferred stays rasterized).
2. **Direct lighting pass (ReSTIR DI / RTXDI or native):** per-pixel reservoir
   sampling over all analytic lights → noisy direct radiance + RT shadow signal.
3. **Final-gather GI pass (RT, GLSL):** one indirect ray/pixel; at the hit, shade
   with direct + terminate indirect into the **DDGI cache** (`gatherDDGI`), giving
   multi-bounce. Output noisy diffuse-indirect + hit distance.
4. **Reflection pass (RT, GLSL):** one ray/pixel along the GGX-importance-sampled
   reflection; indirect term from the cache. Output noisy specular + hit distance.
5. **Denoise (NRD):** SIGMA(shadows) + ReBLUR/ReLAX(diffuse) + ReBLUR/ReLAX(specular),
   using motion vectors, normal/roughness, depth, hit distances.
6. **DDGI update** continues each frame as today (cache stays current).
7. **Composite** denoised diffuse-indirect + specular + direct into `lightAccum`,
   respecting existing exposure/tonemap/TAA/bloom chain.

Ray budgets, reservoir counts and denoiser presets are driven by the existing
`LumeniteQuality` levels (Low…Cinematic). Resolution-scale + checkerboard options
reuse `resolutionScale`.

## 9. Data / API changes

- **`LumeniteBackend`** gains `HybridPathTraced` (real-time per-pixel). Existing
  values kept; serialized by stable name/alias.
- **`LumeniteRenderData` / `LumeniteParams`** gain: per-pixel RT enable, ray budgets,
  reflection roughness cutoff, denoiser mode + strength, ReSTIR sample/reuse counts,
  reference-accumulation toggle (reserved for C). Defaults preserve current behavior.
- **New debug modes**: noisy-vs-denoised, reflection-only, direct-only, ReSTIR
  reservoir viz, ray-count heatmap (extends `LumeniteDebugMode`).
- **Inspector**: new controls grouped under the Luminite settings, consistent with
  existing conventions (and the asset-picker rule where any slot selects an asset).
- **Capabilities**: `LumeniteCapabilities` already detects HW RT; backend resolution
  extended so `HybridPathTraced` is chosen only when supported, else graceful
  fallback.

## 10. Rename: Lumenite → Luminite

Mechanical, done as an **isolated final stage** (after features land and verify, to
avoid churn against current in-flight edits):

- Dirs: `Engine/Lumenite` → `Engine/Luminite`; `src/Vulkan/RayTracing/VulkanLumeniteHardware.*`
  → `VulkanLuminiteHardware.*`; shaders `lumenite_*` → `luminite_*`.
- Namespace `Luma::Lumenite` → `Luma::Luminite`; classes/types `Lumenite*` → `Luminite*`;
  CMake target `LumaLumenite` → `LumaLuminite`; XGraph `LumeniteNodes` + registry/catalog.
- Docs, `.agent/STATUS-LUMENITE.md` → `STATUS-LUMINITE.md`, roadmap entry.
- **Compatibility:** serialization/reflection reads **both** old `"Lumenite*"` and new
  `"Luminite*"` type/field keys (alias table); writes new keys. Existing
  `TestProject.luma` and user scenes load unchanged. A test asserts an old-key scene
  still deserializes.

## 11. Verification (per stage, on the RTX GPU)

- RTXGI DDGI confirmed going **active** on this machine (closes roadmap item).
- Each new pass: Vulkan validation clean; captured viewport screenshots (noisy +
  denoised); before/after comparison images.
- Frame-time measured per quality preset on the RTX GPU; reported as measured, not
  estimated.
- Fallback path verified still works with HW RT force-disabled.
- Rename: full build + existing Luminite/engine tests green; old-key scene load test.
- Diff reviewed for scope before each commit; unrelated in-flight changes preserved.

## 12. Left to the builder (settle during implementation)

- Exact NRD denoiser variant per signal (ReBLUR vs ReLAX) and preset tuning.
- RTXDI-vs-native ReSTIR decision (bounded spike, per §7) and reservoir counts.
- Motion-vector target format adaptation for NRD; any extra GBuffer channel NRD needs
  (e.g. view-Z, packed normal-roughness) added minimally.
- Descriptor-set/bindings layout for the new passes.
- New shader file names (following `luminite_*` convention once renamed).
- Per-quality ray budgets and checkerboard/resolution-scale specifics.

## 13. Staging (for the plan)

0. Vendor NRD (+ RTXDI), wire builds, review licenses. **No behavior change yet.**
1. Confirm/finish existing DDGI HW path goes active on RTX; reconcile status.
2. GBuffer additions + motion-vector adaptation for denoising inputs.
3. Final-gather GI RT pass → NRD diffuse → composite.
4. RT reflections pass → NRD specular → composite.
5. ReSTIR direct lighting + RT shadows → NRD/SIGMA → composite.
6. Quality presets, debug modes, Inspector controls, capability gating + fallback.
7. Measurement + tuning on RTX; before/after captures.
8. Rename Lumenite → Luminite (isolated), compat aliases + test, docs/roadmap.

Each stage builds and is verified before the next; nothing left stubbed.

---

## Open questions for you

1. **Branch / working tree.** The tree currently has substantial uncommitted
   in-flight edits on `dev`. For a project this size I'd like to work on an isolated
   feature branch/worktree. How do you want the current in-flight work handled first
   (commit it, or leave it and I branch from here and preserve it)?
2. **RTXDI vs native ReSTIR.** Fine to proceed with the §7 stance (prefer RTXDI,
   fall back to a complete native GLSL ReSTIR only if integration is incompatible)?
3. Anything in §2/§3 you'd add or cut — especially the non-goals.
