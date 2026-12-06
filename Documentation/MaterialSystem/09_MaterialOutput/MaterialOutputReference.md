---
title: Material Output Reference
description: Material Output pin indices, defaults, stages and setting-dependent use.
slug: /materials/output
category: Materials
sidebar_position: 9
audience:
  - Developers
  - Technical Artists
  - Shader Programmers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Output Reference

## Purpose and input indexing

Every graph has one `MaterialOutput` node. Its descriptor contains 25 ordered
inputs. Links use the zero-based indices below. Inputs not used by the active
settings are ignored; if a connection exists to an ignored pin, translation
adds a warning. A disconnected, used input receives the registry default shown
below.

| Index | Pin | Type | Default | Stage / role |
| ---: | --- | --- | --- | --- |
| 0 | BaseColor | Float3 | `(0,0,0)` | Pixel; surface albedo |
| 1 | Metallic | Float1 | `0` | Pixel; metallic response |
| 2 | Specular | Float1 | `0.5` | Pixel; dielectric reflectance control |
| 3 | Roughness | Float1 | `0.5` | Pixel; surface roughness |
| 4 | Anisotropy | Float1 | `0` | Pixel; anisotropic response |
| 5 | EmissiveColor | Float3 | `(0,0,0)` | Pixel; also the PostProcess result |
| 6 | Opacity | Float1 | `1` | Pixel; translucent-family surface alpha |
| 7 | OpacityMask | Float1 | `1` | Pixel; Masked surface visibility |
| 8 | Normal | Float3 | `(0,0,1)` | Pixel; tangent-space normal |
| 9 | Tangent | Float3 | `(1,0,0)` | Pixel; tangent-space tangent for anisotropy |
| 10 | WorldPositionOffset | Float3 | `(0,0,0)` | Vertex; world-space displacement |
| 11 | SubsurfaceColor | Float3 | `(1,1,1)` | Pixel; Subsurface/TwoSidedFoliage data |
| 12 | CustomData0 | Float1 | `0` | Pixel; ClearCoat amount |
| 13 | CustomData1 | Float1 | `0` | Pixel; ClearCoat roughness |
| 14 | AmbientOcclusion | Float1 | `1` | Pixel; ambient occlusion |
| 15 | Refraction | Float1 | `1` | Pixel; translucent refraction input |
| 16 | PixelDepthOffset | Float1 | `0` | Pixel; optional depth offset |
| 17 | CustomUV0 | Float2 | `(0,0)` | Vertex; emitted only when connected |
| 18 | CustomUV1 | Float2 | `(0,0)` | Vertex; emitted only when connected |
| 19 | CustomUV2 | Float2 | `(0,0)` | Vertex; emitted only when connected |
| 20 | CustomUV3 | Float2 | `(0,0)` | Vertex; emitted only when connected |
| 21 | CustomUV4 | Float2 | `(0,0)` | Vertex; emitted only when connected |
| 22 | CustomUV5 | Float2 | `(0,0)` | Vertex; emitted only when connected |
| 23 | CustomUV6 | Float2 | `(0,0)` | Vertex; emitted only when connected |
| 24 | CustomUV7 | Float2 | `(0,0)` | Vertex; emitted only when connected |

The registry descriptors are authoritative for names, types, defaults and
indices. The compiler's `IsVertexPin` and `PinUsed` rules determine stage and
setting eligibility.

## Surface output availability

The translator accepts BaseColor, Metallic, Specular, Roughness, Anisotropy,
EmissiveColor, Normal, Tangent, AmbientOcclusion, WorldPositionOffset,
PixelDepthOffset and CustomUV pins for Surface domain, subject to shading-model
specific rules. Opacity is used for translucent-family blend modes and is also
enabled for Subsurface and TwoSidedFoliage. OpacityMask is used only for
Masked blend mode. Refraction requires a translucent-family mode and a
non-`None` refraction method. SubsurfaceColor is accepted by Subsurface and
TwoSidedFoliage; CustomData0 and CustomData1 are accepted by ClearCoat.

These are compiler input-eligibility rules. A pin being accepted does not
guarantee that the renderer gives it a meaningful visual effect in every
pipeline pass.

The current GBuffer and shared lighting source do not consume the material
Anisotropy or Tangent fields. They can be represented and translated, but
anisotropic lighting is not established by these pins in the inspected
renderer. See [Physically Based Rendering](../14_PBR/PhysicallyBasedRendering.md).

### Complete setting decision table

| Output input(s) | PostProcess | Surface Opaque/Masked | Surface Translucent/Additive/Modulate |
| --- | --- | --- | --- |
| EmissiveColor | Used as post-process result | Used | Used |
| WorldPositionOffset, PixelDepthOffset, CustomUV0–7 | Not used | Eligible | Eligible |
| BaseColor, Metallic, Specular, Roughness, Anisotropy, Normal, Tangent, AmbientOcclusion | Not used | Used except for Unlit | Used except for Unlit |
| Opacity | Not used | Used for Subsurface/TwoSidedFoliage only | Used by Translucent/Additive; ignored by Modulate |
| OpacityMask | Not used | Used only for Masked | Not used |
| Refraction | Not used | Not used | Translucent/Additive sample the scene; Modulate does not sample it, but a non-None method disables its fixed-function blend |
| SubsurfaceColor | Not used | Used for Subsurface/TwoSidedFoliage | Used for Subsurface/TwoSidedFoliage |
| CustomData0, CustomData1 | Not used | Used for ClearCoat | Used for ClearCoat |

This table applies the translator's `PinUsed` eligibility checks. A row marked
used can still be ignored by the selected fragment template or lighting
implementation. Conversely, an unused input can remain connected and
serialized; the translator reports it as ignored rather than deleting the
edge. The per-shading-model breakdown is in the
[Material Compatibility Matrix](../Appendices/MaterialCompatibilityMatrix.md).

### Output-value path by pass

| Pass family | Vertex output handling | Pixel output handling | Actual consumer |
| --- | --- | --- | --- |
| GBuffer (Opaque/Masked) | WorldPositionOffset and connected CustomUV outputs are placed in `MaterialVertex` | Writes BaseColor/model ID, PixelNormal/Roughness, Metallic/Specular/AO, Emissive, and model-specific CustomData targets | Deferred lighting reads packed GBuffer values; Anisotropy and Tangent are not packed |
| DepthOnly | Vertex deformation is available through the shared material vertex function | `LumaShadePixel` runs only for Masked or nonzero PixelDepthOffset permutations | Masked discard and pixel depth; other pixel attributes do not affect this target |
| SelectionMask | Vertex deformation is available through the shared material vertex function | `LumaShadePixel` runs for Masked or nonzero PixelDepthOffset; masked coverage clips, translucent coverage does not | Coverage/visibility mask, not the final lit surface |
| Forward | Vertex deformation is available through the shared material vertex function | Uses BaseColor, Metallic, Specular, Roughness, AO, Normal, Emissive and model-specific data; blend/refraction branches determine opacity use | Forward lighting and compositing; current call does not consume Anisotropy or Tangent |
| PostProcess | No mesh material vertex inputs | EmissiveColor is the authored image result | Fullscreen shader mixes it with current Post Process Input 0 by volume weight |

For the current Vulkan GBuffer, RT0 stores clamped BaseColor and the shading
model ID; RT1 stores encoded pixel normal and clamped Roughness; RT2 stores
Metallic, Specular and AO; RT3 stores nonnegative Emissive; RT4 stores
ClearCoat's two custom values or Subsurface/TwoSidedFoliage color and Opacity.
Other shading models write zero to RT4. Tangent and Anisotropy are copied into
the intermediate `MaterialPixel` structure but have no consumer in the
inspected GBuffer writer or forward-lighting call.

The forward shader checks Modulate before Refraction. With Refraction set to
None, Modulate outputs material color with alpha 1 and the pipeline applies
destination-color blending; Opacity is ignored. A non-None Refraction method
sets the GPU `usesRefraction` flag and disables fixed-function blending, but
the Modulate shader branch still does not sample Scene Color. In that
configuration the material color is written without Modulate multiplication
or a refraction composite. Translucent uses premultiplied color and opacity,
while Additive uses color multiplied by opacity. With Refraction enabled,
Translucent mixes the background with material color by opacity; Additive adds
the opacity-scaled material color to the background. These Modulate
interactions are source-derived rather than independently covered by a render
fixture.

Generated pass source has one material function body reused by pass-specific
templates. Thus, an output link being accepted during translation does not
mean that the same field changes every generated pass in the same way. Check
the template and pass defines when tracing an output across depth, selection,
GBuffer and forward rendering.

### Vertex outputs and interpolation boundary

WorldPositionOffset and CustomUV0–7 are compiled in the vertex stage. The
translator skips a CustomUV output entirely when it has no incoming link;
the default `(0,0)` shown in the descriptor is not emitted as an explicit
override of the mesh UV. If connected, the compiler adds the assigned value
to `MaterialVertex` and sets that UV's mask bit.

Other Material Output inputs are evaluated in the pixel stage. A
pixel-only expression directly feeding a vertex output fails translation.
Use `VertexInterpolator` only when a value can be evaluated at vertices and
is a supported numeric float; texture handles and booleans cannot cross that
interpolation boundary. This may change interpolation quality and should not
be treated as equivalent to per-pixel evaluation.

### Normal ordering and PixelNormalWS

The compiler special-cases Normal: if the pin is active and connected, it
compiles that subgraph first and emits `LumaSetPixelNormal(...)`. Later
pixel-stage nodes that read PixelNormalWS therefore observe the material
normal rather than the original interpolated surface normal. The Normal
output pin is specified as tangent-space data, while PixelNormalWS returns a
world-space value after the material normal is applied.

When Normal is unconnected, the base material pixel setup initializes the
pixel normal from the interpolated world normal. A disconnected Normal pin
does not imply a zero-length normal.

### Interpreting warnings and ignored links

When a linked pin is disabled by material settings, the translator emits a
warning with the form `Pin <name> is ignored for <reason>`. The graph still
contains the original wire. Common reasons include the selected domain,
blend mode, refraction method or shading model. This warning is useful for
distinguishing a graph-link failure from a valid but inactive material
attribute.

The Stats panel exposes translator warnings separately from errors and from
GPU compile output. A warning does not, by itself, mean the graph failed to
translate. It does mean the current settings permutation did not consume the
linked value.

## Post-process output

For `PostProcess` domain, only EmissiveColor is the material result. The
fullscreen fragment template samples the current Post Process Input 0 and
mixes it with the material emissive output using the post-process weight
stored in the push-constant field named `opacityMaskClip`. This renderer path
is present in the inspected Vulkan backend. Exact ordering and scheduling by
post-process location/priority are a separate renderer question.

## Evaluation order and normals

The translator compiles a connected, used Normal input before other outputs.
It calls `LumaSetPixelNormal` with that tangent-space normal so later
pixel-stage expressions can read PixelNormalWS. It then visits the remaining
descriptor inputs and compiles only those enabled by settings. Output work is
memoized by node, output pin, function scope and shader stage.

## Common authoring mistakes

* Connecting a color only to BaseColor while selecting `Unlit`; the material
  still emits the shader but the active unlit forward path uses emissive color.
* Connecting Opacity when using Opaque or Masked blend mode and expecting
  translucent alpha compositing. Select a translucent-family mode for Opacity.
* Connecting OpacityMask without choosing Masked blend mode.
* Feeding a pixel-only expression to WorldPositionOffset or CustomUV.
* Assuming an unused output link always fails compilation; it may be ignored
  with a warning instead.
* Confusing Normal's tangent-space input with world-space normal expression
  outputs.
* Connecting an output field that is admitted by the translator but not
  consumed by the inspected lighting shaders, such as Anisotropy/Tangent.
* Expecting an unconnected CustomUV pin to replace the mesh UV with its
  descriptor default.
* Reading PixelNormalWS in a subgraph that is compiled for a vertex-stage
  output.
* Treating a connected-but-disabled output pin as a compile error rather than
  an ignored-link warning.

## Source references

* `Engine/Material/Graph/src/Expressions/UtilityFunctionsOutput.cpp`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Material/Compiler/src/Expressions/Utility.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`
* `Engine/Rendering/Vulkan/shaders/material_pixel.glsl`
* `Engine/Rendering/Vulkan/shaders/material_template.vert`
* `Engine/Rendering/Vulkan/shaders/material_gbuffer.frag`
* `Engine/Rendering/Vulkan/shaders/material_forward.frag`
* `Engine/Rendering/Vulkan/shaders/material_depth.frag`
* `Engine/Rendering/Vulkan/shaders/material_selection.frag`
* `Engine/Rendering/Vulkan/shaders/material_params.glsl`
* `Engine/Rendering/Vulkan/shaders/material_postprocess.frag`
* `Tests/Material/ExpressionRegistryTests.cpp`
