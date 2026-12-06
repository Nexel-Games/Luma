---
title: Material Blend Modes
description: Opaque, Masked, Translucent, Additive and Modulate material behavior.
slug: /materials/blend-modes
category: Materials
sidebar_position: 11
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Blend Modes

## Supported values and pass selection

| Blend mode | Surface passes | Output convention / behavior |
| --- | --- | --- |
| Opaque | GBuffer, DepthOnly, SelectionMask | Writes deferred surface data; no alpha compositing. |
| Masked | GBuffer, DepthOnly, SelectionMask | Discards when `OpacityMask < opacityMaskClip`. |
| Translucent | Forward, SelectionMask | Premultiplied colour with source-over blending, unless refraction composites scene colour directly. |
| Additive | Forward, SelectionMask | Adds `color * opacity` to the target, unless refraction performs the explicit composite. |
| Modulate | Forward, SelectionMask | Normally multiplies the destination by material colour; a non-None Refraction method disables blending even though the Modulate shader branch does not sample Scene Color. |

PostProcess domain selects its own fullscreen pass regardless of blend mode.

## Opaque

Opaque surfaces use the deferred GBuffer path and depth writes. The material
does not use the Opacity pin for surface compositing. Scene Depth and Scene
Color expressions with translucent-only restrictions are unavailable in
Opaque surface materials.

## Masked

Masked mode uses the deferred passes and the fragment template discards a
fragment exactly when:

```text
opacityMask < opacityMaskClip
```

Therefore values equal to the threshold survive. The threshold is passed as a
per-draw push constant. Masked uses OpacityMask, not the Translucent-family
Opacity blending path. It is appropriate for cutouts such as foliage when a
binary coverage decision is acceptable; it does not provide fractional
transparency.

## Translucent

The forward shader clamps Opacity to `[0,1]`, computes the lit or unlit
surface colour, emits `color * opacity` and alpha `opacity`, and uses
premultiplied source-over blending (`ONE`, `ONE_MINUS_SRC_ALPHA`). Forward
surfaces depth-test against opaque depth but do not write depth in the
pipeline state.

When refraction is enabled, the shader samples the opaque scene-colour copy
and mixes the sampled background with the material result using Opacity.
Fixed-function blending is disabled for this explicit-composite path.

## Additive and Modulate

Additive uses `ONE, ONE` colour blending and outputs the opacity-scaled
material colour. Modulate uses destination colour as its source factor with a
zero destination factor; without refraction it outputs material colour with
alpha 1. The Modulate shader branch is selected before the refraction branch,
so it never samples Scene Color. However, the GPU pipeline disables fixed
blending whenever the translucent-family material has a non-None refraction
method. Consequently, Modulate with refraction configured writes the
unmodulated material color instead of the usual destination-color product.
Opacity is ignored in both configurations.

### Composite equations

For source colour `C`, destination colour `D`, and clamped opacity `a`, the
fixed-function paths described above correspond to these color equations:

| Mode | Effective source | Color result |
| --- | --- | --- |
| Translucent | `C * a`, with source factor One | `C * a + D * (1 - a)` |
| Additive | `C * a`, with source factor One | `C * a + D` |
| Modulate | `C`, source factor DestinationColor, destination factor Zero | `C * D` |

These equations describe the color channel combination for the inspected
pipeline state. Alpha-channel factors, attachment formats, HDR range,
exposure and later post-processing can change how the resulting image should
be interpreted. In particular, Translucent is premultiplied-alpha output;
do not apply an additional `C * a` in a downstream consumer. The Modulate
equation applies only when Refraction is `None`; with a non-None method, the
pipeline disables blending and the shader writes the source color without
sampling the background.

### Refraction branch

The forward shader uses the opaque scene-color copy for refraction rather than
the current arbitrary translucent stack. Two methods are currently mapped:

| Method | Screen-space offset in the inspected shader |
| --- | --- |
| `IndexOfRefraction` | View-space normal XY multiplied by `(Refraction - 1) * 0.1` |
| `PixelOffset` | View-space normal XY multiplied by Refraction and viewport inverse size |
| `None` | No refraction output is used by the translator |

For a Translucent surface, the refraction branch composites the sampled
background with the surface contribution using Opacity. Additive adds the
opacity-scaled material contribution to the sampled background.
Fixed-function blending is disabled for these explicit-composite branches so
the sampled background is not combined a second time by the attachment blend
state. Modulate does not reach the shader's refraction branch. Its pipeline
still disables fixed blending when refraction is configured, so the resulting
output is the material color without a scene sample or destination
multiplication.

The Refraction output pin is eligible only when the blend mode is
Translucent, Additive or Modulate and the refraction method is not `None`.
Translucent and Additive consume the value in the Vulkan fragment shader.
Modulate does not sample it, but the non-None method still disables the
pipeline's fixed-function blend. A connected graph link alone does not enable
refraction.

## Blend-mode selection checklist

| Desired result | Choose | Avoid |
| --- | --- | --- |
| Solid surface with depth write | Opaque | Expecting Opacity to blend |
| Binary alpha-cutout | Masked | Expecting semi-transparent edges from the mask |
| Alpha-composited glass/particle | Translucent | Treating the output as straight-alpha source |
| Add material light/color without source-over | Additive | Assuming destination is attenuated |
| Multiply/tint the background | Modulate | Expecting physically based transmission |
| Refracted opaque background | Translucent or Additive plus a non-None refraction method | Expecting Modulate to refract or refraction to sample prior transparent draws |

`Blend Mode` also affects the expression compatibility of SceneDepth,
SceneColor and SceneTexture. The compiler's exact diagnostics for those
nodes are in the [Error Catalog](../Appendices/MaterialErrorCatalog.md).

## Ordering and limitations

The renderer stable-sorts visible translucent instances back-to-front using
the squared distance from the camera to each transformed mesh-bounds center.
Equal distances preserve the original scene order. It does not sort triangles
or material sections independently; sections are emitted in mesh order, so
intersecting or large multi-section objects can still blend incorrectly.

If any forward material uses refraction, the renderer copies light
accumulation to Scene Color once before drawing the translucent instances.
All refraction samples in that pass read the same snapshot; they do not include
earlier translucent objects. See
[Rendering Integration](../21_Rendering/MaterialRenderingIntegration.md) for
the pass and post-process sequencing details.

The enum/passes and Vulkan blend states are source-confirmed. Rendered
comparison screenshots and interactive positive/negative tests remain
outstanding. Existing `[vulkan][render][translucency]` fixtures check
back-to-front overlap, fixed-function blend examples and a pixel-offset
refraction sample. The combined translucency/post-process render selection
passed in this documentation increment (105 assertions across 8 cases), but
does not cover intersecting geometry or layered refraction. The broader
`[vulkan][render]` selection passed 193 assertions across 17 cases.

## Verification matrix

These checks define the evidence needed to validate a future render capture;
they are not reported as executed tests:

| Test | Graph input | Expected pass/state | Key observation |
| --- | --- | --- | --- |
| Opaque opacity control | Vary Opacity only | GBuffer/depth path, no alpha composite | Final surface coverage remains opaque |
| Mask threshold equality | OpacityMask exactly equals clip | GBuffer/depth path | Fragment survives because discard uses strict `<` |
| Translucent alpha ramp | Opacity 0, 0.5, 1 | Forward premultiplied source-over | Background contribution falls as opacity rises |
| Additive ramp | Opacity 0, 0.5, 1 | Forward additive | Destination is retained and receives source contribution |
| Modulate color | Use known source and target colors | Forward destination-color factor | Output follows per-channel multiplication |
| Refraction method toggle | None vs each supported method on Translucent and Additive | Explicit SceneColor composite | Offset and blend branch change; verify opaque copy contents |
| Modulate/refraction interaction | Compare `None` with non-`None` Refraction and vary Opacity | Modulate forward branch plus pipeline state | `None` uses destination-color blending; non-`None` disables blending but does not sample Scene Color; Opacity has no effect |
| Draw-order comparison | Two intersecting translucent meshes | Forward translucent queue | Record camera-distance sorting and any artifacts |

## Source references

* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`
* `Engine/Rendering/Vulkan/shaders/material_forward.frag`
* `Engine/Rendering/Vulkan/shaders/material_pixel.glsl`
* `Tests/Rendering/MaterialRenderTests.cpp`
