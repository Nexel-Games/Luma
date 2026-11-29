---
title: Material Shading Models
description: DefaultLit, Unlit, Subsurface, ClearCoat and TwoSidedFoliage implementation.
slug: /materials/shading-models
category: Materials
sidebar_position: 12
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Shading Models

## Supported models

The settings enum has five values. The renderer's GPU IDs match the current
shader constants: DefaultLit 0, Unlit 1, Subsurface 2, ClearCoat 3 and
TwoSidedFoliage 4. A GBuffer encode/decode path stores the model identifier
alongside surface data.

## DefaultLit

DefaultLit uses the shared GGX microfacet lighting implementation for sun,
punctual lights and image-based/sky lighting. The dielectric reflectance
parameter contributes to the normal-incidence reflectance; metallic values
blend that dielectric reflectance toward base colour. See
[Physically Based Rendering](../14_PBR/PhysicallyBasedRendering.md).

## Unlit

The forward translucent shader selects EmissiveColor directly when the model
is Unlit, instead of evaluating the lit BRDF. The translator disables
BaseColor, Metallic, Specular, Roughness, Anisotropy, Normal, Tangent and
AmbientOcclusion output pins for Unlit and reports connected values as
ignored. EmissiveColor, WorldPositionOffset, PixelDepthOffset and Custom UVs
remain eligible according to their general domain rules.

## Subsurface

The Subsurface model accepts SubsurfaceColor and Opacity. Its direct-light
code wraps light across the terminator using a wrap term influenced by
`1 - opacity`, tints the wrapped diffuse contribution by subsurface colour,
and adds a back-transmission lobe toward the view direction. This is a
specific shader implementation, not a general volumetric scattering model.

## Clear Coat

Clear Coat uses CustomData0 as coat amount and CustomData1 as coat roughness.
The lighting shader clamps coat amount to `[0,1]` and coat roughness to
`[0.02,1]`, computes a second GGX lobe with dielectric F0 of `0.04`, and
attenuates the base response by the coat Fresnel term. The CustomData pins are
enabled only for this shading model.

## TwoSidedFoliage

TwoSidedFoliage accepts SubsurfaceColor and Opacity. Its lighting adds a
back-facing diffuse transmission term tinted by the subsurface colour and
base albedo. Two-sided rasterization is a separate `twoSided` setting: when
enabled, the pixel setup flips the world normal for back-facing fragments.
The shading model name alone does not prove culling is disabled.

## Shader data and direct-light terms

The GBuffer stores the shading-model identifier separately from the packed
material fields. Its custom-data attachment is interpreted as follows:

| Model branch | Custom data channels | Additional control |
| --- | --- | --- |
| Subsurface | RGB = SubsurfaceColor; A = Opacity | Opacity is clamped in the lighting branch. |
| TwoSidedFoliage | RGB = SubsurfaceColor; A = Opacity | Back-facing diffuse transmission also uses BaseColor. |
| ClearCoat | R = CustomData0; G = CustomData1 | Coat amount and coat roughness are clamped in the lighting branch. |
| DefaultLit / Unlit | No special custom-data interpretation in this path | Regular fields or emissive are used instead. |

These are shader packing rules, not a general asset format. The graph output
pin names remain the same for all models; the selected model changes their
meaning and whether the compiler admits them.

### Subsurface and TwoSidedFoliage implementation

The subsurface branch treats `Opacity` as an authored thinness control in
addition to its Surface/Translucent role. It computes
`w = 1 - clamp(Opacity, 0, 1)` and wraps direct light past the normal
terminator:

```text
wrap = max((dot(N, L) + w) / (1 + w), 0)
front = specular * NdotL
      + diffuse * (NdotL + SubsurfaceColor * max(wrap - NdotL, 0))
back = clamp(dot(V, -L), 0, 1)^4
     * SubsurfaceColor * (1 - Opacity) * BaseColor
```

The wrapping term is tinted and grows as opacity decreases. The back term is
a directional heuristic, not light transport through a volumetric object.
The branch returns these terms to the light caller; the direct sun's front
term is shadowed separately, while the transmission term is added without
the surface shadow factor in this code path.

TwoSidedFoliage adds a simpler back-facing lobe:

```text
back = clamp(dot(-N, L), 0, 1)
     * SubsurfaceColor * BaseColor / PI
```

This term uses light direction and the shader's normal orientation. It does
not by itself disable face culling. For a leaf-card asset, both the material
`twoSided` setting and the model's back-light response must be considered.

### Clear Coat implementation

Clear Coat uses a second dielectric GGX lobe over the base response:

1. Clamp coat amount to `[0,1]`.
2. Clamp coat roughness to `[0.02,1]`.
3. Evaluate the coat Fresnel using F0 `0.04`.
4. Evaluate a second GGX distribution and Smith geometry term at the coat
   roughness.
5. Attenuate the base diffuse-plus-specular response by `(1 - Fc)`, add the
   coat specular response, then multiply by `NdotL`.

The coat is not represented by simply increasing BaseColor or Specular. An
empty CustomData0/1 input receives the registry defaults, so a ClearCoat
material with no connected coat values can still use those defaults. Verify
the final serialized input defaults before comparing to another engine.

### Unlit implementation

Unlit is selected in the forward shader by the shading-model ID. The
translucent forward branch chooses EmissiveColor as the unlit surface colour
instead of evaluating the lit response. For opaque/deferred rendering, the
graph compiler still admits EmissiveColor while its `PinUsed` rule rejects
the ordinary lit fields for Unlit and reports a warning for connected pins.
The exact path depends on blend mode: do not infer all Unlit rendering from
the translucent shader branch alone.

### DefaultLit implementation

DefaultLit uses the shared GGX direct and environment implementation
described in the [PBR reference](../14_PBR/PhysicallyBasedRendering.md).
The GBuffer carries albedo, metallic, specular, roughness, normal, AO and
emissive into deferred lighting. The forward translucent path evaluates
lighting during its material pass. Both include the shared BRDF helper, but
the input assembly and screen-composition stages differ.

## Features not demonstrated by current shader consumption

The graph schema exposes Anisotropy and Tangent output fields, but the
inspected GBuffer/lighting shaders do not read either field. The model
descriptors and output pins therefore do not establish anisotropic BRDF
support. This is a source-confirmed implementation gap recorded for follow-up.

## Verification status

Enum, translator eligibility, GBuffer writes and forward shader branches are
source-confirmed. Visual appearance, energy conservation and shadow behavior
have not been independently measured in this documentation pass.

### Model verification cases

| Case | Source-level expectation | Not proven by the source summary |
| --- | --- | --- |
| DefaultLit, Metallic 0 | Dielectric F0 from Specular; diffuse remains | Exact match to a reference BRDF render |
| Unlit, EmissiveColor connected | Emissive output is selected; ordinary lit fields are ignored | Tone-map appearance at every blend mode |
| Subsurface, low Opacity | More wrapped/back-transmitted contribution | Physical thickness or volumetric scattering |
| ClearCoat, CustomData0 0 vs 1 | Second GGX layer changes the response | Energy conservation for every parameter combination |
| TwoSidedFoliage, twoSided off/on | Model adds back-light term; setting changes raster/normal handling | Correct foliage shadowing and winding in all passes |

Run each case with identical geometry, lights, exposure and camera. Keep
renderer mode and blend mode fixed while comparing shading-model behavior;
otherwise pass selection changes along with the BRDF.

## Source references

* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Rendering/Vulkan/shaders/lighting_common.glsl`
* `Engine/Rendering/Vulkan/shaders/material_forward.frag`
* `Engine/Rendering/Vulkan/shaders/material_gbuffer.frag`
* `Engine/Rendering/Vulkan/shaders/material_pixel.glsl`
