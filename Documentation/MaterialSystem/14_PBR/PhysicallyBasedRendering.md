---
title: Physically Based Rendering
description: Material inputs and the inspected GGX lighting implementation.
slug: /materials/pbr
category: Materials
sidebar_position: 14
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Physically Based Rendering

## Scope

This page describes the inputs and equations in the inspected Vulkan
DefaultLit shader. It does not claim that every exposed output field is used
or that the current renderer matches a particular external reference
implementation pixel-for-pixel.

## Material inputs

| Input | Meaning in the inspected path |
| --- | --- |
| Base Color | Diffuse albedo for dielectric surfaces and the metallic reflection colour at full metallic. |
| Metallic | Interpolates dielectric reflectance toward Base Color. |
| Specular | Controls dielectric normal-incidence reflectance in the shared lighting helper. |
| Roughness | Controls microfacet lobe width; shader clamps to its valid epsilon range. |
| Normal | Supplies the shading normal when connected and valid. |
| Ambient Occlusion | Modulates the ambient/indirect contribution in the GBuffer lighting path. |
| Emissive Color | Added as emitted light for lit surfaces; selected directly by Unlit forward shading. |
| Opacity | Used by translucent-family blend paths and some shading models. |
| Anisotropy, Tangent | Graph data fields exist, but the inspected lighting shaders do not consume them. |

These are not all interchangeable: the translator enables output pins based
on domain, blend mode and shading model. Consult the
[Material Output Reference](../09_MaterialOutput/MaterialOutputReference.md).

## Microfacet model

`lighting_common.glsl` implements a Cook-Torrance-style microfacet specular
response using:

1. **GGX/Trowbridge-Reitz normal distribution** for the microfacet
   distribution term.
2. **Smith geometry attenuation** for masking and shadowing.
3. **Schlick Fresnel approximation** for view-angle reflectance.
4. A diffuse term reduced by the metallic contribution.

The direct-light helper combines the BRDF response with light colour,
attenuation and `N·L`. The same common implementation is used for supported
directional and punctual light evaluation. Environment/sky contribution is
evaluated separately and combined with material response.

The exact constants, epsilon clamps, roughness remapping and ambient
approximation are shader implementation details; `lighting_common.glsl` is
the authoritative source. Do not present them as user-adjustable material
settings unless they appear in the actual graph/API.

### Direct-light equations

The inspected shared shader computes the following terms. Symbols below match
the shader's intent; small denominator guards and input clamps are shown where
they materially affect reproduction.

1. Let `N`, `V`, and `L` be the shading normal, view direction and light
   direction; let `H = normalize(V + L)`.
2. The normal distribution uses `a = roughness²` and `a2 = a²`:

   ```text
   D = a2 / (PI * (NdotH² * (a2 - 1) + 1)² + 0.0001)
   ```

3. Smith masking-shadowing uses the Schlick-GGX approximation. With
   `k = (roughness + 1)² / 8`, each term is
   `G1(x) = x / (x * (1 - k) + k)` and `G = G1(NdotV) * G1(NdotL)`.
4. Schlick Fresnel is
   `F = F0 + (1 - F0) * clamp(1 - HdotV, 0, 1)^5`.
5. The specular lobe is
   `D * G * F / (4 * NdotV * NdotL + 0.0001)`.
6. Diffuse energy is reduced by Fresnel and metallic:
   `kD = (1 - F) * (1 - metallic)`, then
   `diffuse = kD * albedo / PI`.
7. DefaultLit combines `(diffuse + specular) * NdotL` before light color,
   intensity, attenuation and (for the sun's front lobe) the sun shadow.

`NdotV` is clamped to at least `0.001`; `NdotL` and `NdotH` are clamped to
non-negative values. The equations shown here are for the DefaultLit lobe;
Subsurface, ClearCoat and TwoSidedFoliage add their documented terms. Do not
reimplement these equations in a Custom node merely to reproduce the current
shader: the engine can change the implementation without changing material
assets.

### Input conversion and clamps

| Input | Shader-side handling | Authoring consequence |
| --- | --- | --- |
| Base Color | Read as albedo; used in F0 interpolation for metals | Use linearized material color values as required by the source texture/sampler path. |
| Metallic | Used in `mix(dielectricF0, albedo, metallic)` and `1-metallic` diffuse suppression | Intermediate values intentionally blend; there is no semantic metal/non-metal classifier. |
| Specular | Dielectric F0 is `0.08 * Specular` | At `Specular = 0.5`, F0 is 0.04. It does not directly scale the final BRDF output. |
| Roughness | Feeds GGX distribution, geometry and environment selection; individual paths clamp or floor it | Zero is not a perfectly safe ideal mirror. Confirm the exact path before relying on endpoints. |
| Normal | Used after material normal setup; surface normal may be flipped for two-sided rasterization | A tangent-space map must be decoded and transformed before supplying this field. |
| Ambient Occlusion | Multiplies the ambient/IBL contribution in the inspected function | It is not applied as a multiplier to direct sun/punctual lighting in this helper. |
| Emissive Color | Added by the calling surface shader after lighting | Emission is not multiplied by the diffuse BRDF; its exposure/tonemap depends on render stage. |

These are source-level behaviors. The table is not a universal PBR contract
and does not substitute for checking each material path's parameter packing
and GBuffer decode.

### Point and spot light response

The shared shader supports up to `MAX_LIGHTS = 16` punctual entries. Directional
entries use their direction and unit attenuation. Point and spot entries use
distance attenuation:

```text
ratio = distance / max(range, 0.001)
window = clamp(1 - ratio^4, 0, 1)
attenuation = window² / (distance^falloffExponent + 1)
```

Spot lights multiply by a squared cone ramp between their outer and inner
cosine values. A light type identified as tube currently follows the point
light branch. These are lighting-system inputs, not material properties; a
material author cannot correct a wrong light range or falloff by changing
roughness or Specular.

The directional sun uses cascaded PCSS shadows. Punctual-light contribution
in the inspected helper is not multiplied by the sun-shadow function. Shadow
availability therefore depends on the light type and renderer path, not only
on the graph's Normal and Base Color values.

### Ambient and environment contribution

The environment response uses the view-dependent rough Fresnel term:

```text
Fenv = F0 + (max(1 - roughness, F0) - F0) * (1 - NdotV)^5
kdIBL = (1 - Fenv) * (1 - metallic)
ambient = (diffuseIBL + specularIBL) * max(skyHorizonIntensity, 0) * AO
```

When the material environment map is enabled, the shader approximates diffuse
irradiance from a high-mip sample and rough specular reflection from another
roughness-selected mip. Otherwise, it uses either the captured sky-light
cube plus spherical-harmonic diffuse irradiance, or an analytic sky/ground
hemisphere fallback. The specular environment path uses the shader's analytic
split-sum BRDF approximation.

The normal-map direction, camera direction, environment map, sky-light
capture, AO and tone-mapping state all influence appearance. A single
BaseColor/Roughness comparison cannot isolate the BRDF response unless those
conditions are held constant.

## Metallic and dielectric response

At metallic 0, the material uses a dielectric reflectance controlled by
Specular while Base Color contributes diffuse colour. At metallic 1, the
diffuse contribution is suppressed and Base Color supplies the coloured
reflectance. Intermediate metallic values blend between these behaviors.

Use metallic values that correspond to material composition rather than as a
generic brightness control. Non-metals generally use low metallic; conductive
surfaces are typically near 1. This is authoring guidance, not an engine
validation rule.

## Roughness

Lower roughness creates a sharper specular lobe; higher roughness spreads
reflection over a wider angular range. The shader clamps roughness away from
zero to avoid singular behavior. A material that appears flat may also have
incorrect normals, missing lighting, or an unsuitable preview environment;
roughness alone is not a sufficient diagnosis.

## Normal and ambient occlusion

Normal input changes the surface orientation used by lighting. A normal map
must be decoded and transformed in the correct tangent basis by its graph;
connecting a colour sample directly is not automatically equivalent to a
normal-map node. Ambient occlusion affects indirect/ambient response in the
inspected implementation and should not be used to darken direct light.

## Other shading models

Subsurface, ClearCoat and TwoSidedFoliage add specialized shader branches.
Their implementation is described in
[Material Shading Models](../12_ShadingModels/MaterialShadingModels.md).
Unlit bypasses the lit BRDF. Anisotropy and Tangent are present in data but
currently have no effect in the inspected lighting shaders.

## Verification

The equations and field use are source-confirmed, not validated against
rendered reference captures in this increment. A full PBR guide should add
controlled material renders, known light/environment conditions and captured
comparisons after the renderer test scene is available.

### Controlled comparison checklist

For a reproducible engine-side comparison:

1. Use one fixed mesh, camera transform, exposure and renderer configuration.
2. Use one light at a time; record its type, direction, range, falloff,
   intensity and shadow state.
3. Keep the environment/sky-light mode fixed and record whether the material
   environment map is enabled.
4. Sweep one variable at a time: Metallic, Specular, Roughness, AO or Normal.
5. Capture both the material preview and final viewport output; they may use
   different lighting inputs.
6. Record the graph settings and compiled shader fingerprint with each
   capture so stale pipeline state is detectable.

| Sweep | Hold constant | Expected qualitative change from source |
| --- | --- | --- |
| Metallic 0 to 1 | Base Color, Specular, Roughness, lighting | Diffuse contribution decreases while F0 approaches Base Color. |
| Specular 0 to 1 on dielectric | Metallic 0 and all other fields | Normal-incidence dielectric F0 changes from 0 to 0.08. |
| Roughness low to high | Material and lighting | GGX lobe widens and environment mip selection becomes blurrier. |
| AO 0 to 1 | Direct lights and material | Ambient/IBL changes; direct light is not multiplied by AO in the cited helper. |
| Emissive 0 to positive | All lit inputs | Emissive contribution is added independently of the direct-light BRDF. |

These rows define expectations to test, not results from an executed render.

## Source references

* `Engine/Rendering/Vulkan/shaders/lighting_common.glsl`
* `Engine/Rendering/Vulkan/shaders/material_gbuffer.frag`
* `Engine/Rendering/Vulkan/shaders/material_forward.frag`
* `Engine/Rendering/Vulkan/shaders/material_gbuffer_lighting.frag`
* `Engine/Material/Compiler/src/Translator.cpp`
