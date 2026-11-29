---
title: Material Rendering Integration
description: How graph materials become Vulkan pipelines, parameter blocks and rendered passes.
slug: /materials/rendering
category: Materials
sidebar_position: 21
audience:
  - Rendering Engineers
  - Engine Programmers
  - Shader Programmers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Rendering Integration

## Scope

This article follows the graph material path through the editor scene bridge
and Vulkan renderer. It does not claim that every texture type or every
material feature is production-complete. The material compiler and renderer
share explicit contracts through `CompiledMaterialGpu`, generated GLSL,
parameter layouts, descriptor sets and render-pass targets.

## Scene synchronization and selection

`MaterialSceneBridge::Sync` processes pending LOD builds and material compiles,
invalidates stale texture/mesh/animation resources, then gathers material
paths used by:

* The active preview mesh and its section defaults.
* Mesh assets and material slots on scene mesh-renderer components.
* Additional skeletal meshes.
* Post-process volume material stacks.
* The engine Default Material, which is always included.

The bridge synchronizes each unique path with the renderer. Mesh section
defaults are used when an entity slot is empty. Virtual asset paths are
resolved through the material library's asset resolver.

## Material build and upload

`PrepareGpuMaterial` applies static-switch overrides to the translator,
collects GLSL source for each generated pass/stage, computes a shader-source
fingerprint, maps native settings into GPU fields, resolves texture parameter
overrides, and evaluates the preshader into a parameter block.

`BuildGpuMaterial` compiles each source to SPIR-V, folds result keys into a
shader key and stores the binaries on the GPU material passes. If translation
fails, its node-oriented diagnostics are returned. If shaderc fails, the
bridge returns a `shader compile failed:` message with the first shaderc
diagnostic or log.

`VulkanMaterialSystem::Update` keeps a handle per material key. When the shader
key changes, it prepares the new pass pipelines before replacing the cached
GPU material. If pipeline preparation fails, it reports an error and retains
the previous shaders. When shaders are unchanged, it updates settings that do
not require rebuilding the pipeline in that path (opacity clip and texture
bindings) while parameter blocks can be updated separately.

Invalid handles resolve to the engine default material handle. A material
with no drawable pass is not returned as a drawable resource.

## Parameter and texture bindings

The shared Vulkan material layout uses:

* Set 0 for frame/scene data.
* Set 1 for texture and sampler resources.
* Set 2 for material parameter values.
* Push constants for the model matrix, normal matrix, parameter-block offset,
  object ID, flags and opacity-mask/post-process weight.

Material scalar/vector uniforms occupy `vec4` slots. Scalar values use the
first component. Texture slots encode image and sampler indices in a parameter
slot; generated helpers address bindless 2D and cube arrays and sampler
indices. The parameter block is populated per material draw.

The current material-system `Flush` path notes that the Vulkan texture cache
does not upload cubemaps yet; cube bindings select element zero (white). A
registered cube sampling node and a shader helper therefore do not establish
functional cube asset rendering in this path.

## Surface passes and state

Opaque and Masked materials use GBuffer, DepthOnly and SelectionMask passes.
Translucent-family Surface materials use Forward and SelectionMask. The
deferred renderer's forward path depth-tests translucent surfaces against
opaque depth without writing depth. The material pipeline for the depth-only
pass writes depth and applies slope-scaled bias; it disables face culling for
shadow casters. Other material passes disable back-face culling when
`twoSided` is true. Pixel setup flips the interpolated world normal on
back-facing fragments.

The GBuffer fragment shader writes base color and shading model, pixel normal
and roughness, metallic/specular/AO, emissive, plus selected custom data for
Subsurface, ClearCoat and TwoSidedFoliage. The renderer's lighting code
consumes these attachments.

## Blend behavior

For translucent-family forward materials, opacity is clamped to `[0,1]`.
Without refraction:

* **Translucent:** shader outputs premultiplied `color * opacity` and alpha
  `opacity`; Vulkan uses `ONE, ONE_MINUS_SRC_ALPHA` for colour.
* **Additive:** shader outputs `color * opacity`; Vulkan uses `ONE, ONE`.
* **Modulate:** shader outputs colour and Vulkan uses destination colour as
  the source factor with zero destination factor.

When refraction is enabled for a translucent-family mode, the forward shader
samples the opaque Scene Color copy and performs its own composite, so fixed
function blending is disabled. `IndexOfRefraction` offsets view-space normal
XY by `(refraction - 1) * 0.1`; `PixelOffset` scales normal XY by the refraction
value and viewport inverse size. Additive refraction adds the material
contribution to the sampled background; other refraction modes mix by
opacity.

Masked materials use an explicit discard condition:
`opacityMask < opacityMaskClip`. Equality survives. The clip value is carried
as a per-draw push constant and does not require shader recompilation in the
same-shader update path.

## Translucency ordering

The deferred renderer gathers visible instances that have a resolvable mesh
and at least one section with a drawable `Forward` material. It computes the
distance from the camera to the instance's transformed mesh-bounds center,
stores the squared distance, then stable-sorts instances in descending order
(back to front). Sorting is per instance, not per section or triangle. The
sections of each sorted instance are still drawn in mesh-section order, so
intersecting or large multi-section transparent objects can have incorrect
internal ordering. Stable sorting preserves scene order for equal distances.

The forward pass depth-tests against opaque depth with `LESS_OR_EQUAL` and
does not write depth. If any included forward material uses refraction, the
renderer copies the light-accumulation image to the scene-color texture once,
before drawing translucent instances. Every refracting fragment in that pass
samples this same snapshot of the scene behind the translucent surfaces; it
does not include translucent draws already issued in the pass. This is a
single-layer screen-space lookup, not recursive or per-object refraction.

The existing `[vulkan][render][translucency]` fixtures include back-to-front
overlap and a pixel-offset refraction check. They establish those representative
cases, not correct ordering for intersecting geometry or multiple refractive
layers.

## Post-process integration

Post-process materials execute as fullscreen triangle passes with no mesh
vertex input. Each material's `Post Process Input 0` is a copy of the current
target. Non-positive weights are skipped; accepted weights are capped at one.
Materials are stable-sorted by ascending `postProcessPriority`, so equal
priorities preserve their order in the volume's material list. For each pass,
the renderer copies the current target to the Post Process Input 0 image,
then draws a fullscreen triangle into the target. The shader mixes the copied
input RGB with the material's EmissiveColor using the clamped volume weight
and writes alpha as 1. The next material therefore sees the preceding
material's output. This weight is passed through a push-constant field named
`opacityMaskClip`; it is not the material's Opacity input.

`BeforeTonemapping` and `AfterTonemapping` select separate target groups.
Before-tonemapping materials run on the HDR lighting target. After-tonemapping
materials run on the tone-mapped output when available; the no-bloom/fallback
path uses the HDR light accumulation target as implemented. Existing
`[vulkan][render][postprocess]` fixtures cover image inversion, priority
ordering and skipping a zero-weight material; they do not independently
exercise equal-priority stability or weights above one. The combined
`[vulkan][render][translucency],[vulkan][render][postprocess]` selection passed
in this documentation increment: 105 assertions across 8 test cases.
The broader `[vulkan][render]` selection also passed: 193 assertions across
17 test cases.

## Texture color space and sampling

Texture sampling properties map to sampler settings in the compiler and
parameter block. The `Color` sampler type requests an sRGB view; `Linear`,
`Normal`, `Masks` and `LinearGrayscale` use data-oriented decoding semantics
as defined by `SlotFromProperties` and the texture resource path. The asset
color-space helper first honours Luma texture metadata when present; otherwise
it tokenizes the filename. Color tokens such as `diff`, `albedo`, `basecolor`,
`color` and `emissive` select sRGB, while a list of normal/roughness/metallic/
mask/opacity/height tokens select linear. If no data token matches, the helper
defaults to sRGB.

The bridge's image loader currently enumerates PNG, JPG/JPEG, TGA, BMP, PSD
and GIF. Extension support in this one loader does not establish support in
every importer or runtime resource path.

## Caching and lifecycle boundaries

Shaderc's disk cache stores validated SPIR-V by a key that includes source,
stage, defines, recursively included file contents, shaderc version and
optimization setting. Vulkan graphics pipelines are cached separately by
shader key, pass, two-sided flag, blend mode and render-target generation.
They are retired after the pipeline cache's idle-frame policy. Material
handles and texture resources have their own lifetimes and invalidation
paths.

Do not treat the shader disk cache, Vulkan pipeline cache, material handle
table and asset library as one unified cache. A cache hit at one layer does
not prove that a stale material or texture was refreshed at another layer.

## Source references

* `Editor/MaterialBridge/src/MaterialSceneBridge.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialSystem.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialLayout.cpp`
* `Engine/Rendering/Vulkan/shaders/material_forward.frag`
* `Engine/Rendering/Vulkan/shaders/material_gbuffer.frag`
* `Engine/Rendering/Vulkan/shaders/material_pixel.glsl`
* `Engine/Rendering/Vulkan/shaders/material_postprocess.frag`
* `Engine/Rendering/Vulkan/shaders/material_params.glsl`
* `Engine/Asset/src/TextureColorSpace.cpp`
* `Tests/Rendering/MaterialRenderTests.cpp`
