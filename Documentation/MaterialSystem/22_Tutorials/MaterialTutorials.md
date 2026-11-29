---
title: Material Tutorials
description: Source-grounded starter recipes for common graph material configurations.
slug: /materials/tutorials
category: Materials
sidebar_position: 22
audience:
  - Developers
  - Technical Artists
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Tutorials

## Status

These are reproducible graph recipes based on the inspected node/output
schema. They are **not counted as verified tutorials** until each is built,
saved, reopened and rendered in the editor. No project assets are overwritten
by this guide. The expanded set below contains 25 source-grounded recipes;
none is counted as verified until built, saved, reopened and rendered in the
editor. The assignment's 25-verified-tutorial target remains unmet.

The Debug `LumaEngine` target built successfully in this documentation
increment, but launching it produced only a blank window and native title bar;
the material editor controls were not available. The process was closed
without opening or changing a project asset, so this build does not verify any
tutorial.

All recipes use the graph Material Output node and its zero-based input
indices. See the [Output Reference](../09_MaterialOutput/MaterialOutputReference.md)
for the complete pin table. Use the Python API for exact native graph
construction examples when appropriate.

## Tutorial 1: Opaque dielectric

**Goal:** A simple lit non-metal surface.

1. Create a graph material with Surface domain, Opaque blend and DefaultLit
   shading.
2. Add a `Constant3Vector` for Base Color, for example `(0.35, 0.18, 0.08)`.
3. Add a `Constant` for Roughness, for example `0.55`.
4. Connect the vector output to Material Output input 0 (BaseColor) and the
   scalar output to input 3 (Roughness).
5. Save, compile and preview under a lit scene.

**Expected:** A lit brown dielectric surface. This expected result is a
qualitative check; appearance depends on the light and preview environment.

## Tutorial 2: Translucent water starting point

**Goal:** Configure a translucent surface that can use scene depth and
refraction.

1. Set Surface domain, Translucent blend and DefaultLit shading.
2. Set Refraction to `IndexOfRefraction` and translucency lighting to
   `SurfacePerPixel`.
3. Add a Vector Parameter for water colour and connect it to BaseColor (0).
4. Add `SceneDepth`, connect it to the Input of a `RemapValueRange` node, and
   set InputLow/InputHigh to a scene-dependent range such as `0`/`500` and
   TargetLow/TargetHigh to an opacity range such as `0.1`/`0.8`. Connect its
   result to Opacity (6).
5. Add a `Constant` with value `1.333` and connect it to Refraction (15).
6. Save, compile and inspect against opaque geometry in the scene.

The remap is a demonstration of wiring scene depth to opacity, not a physical
water-absorption model. The exact appearance is not guaranteed by the graph
alone. Scene Depth and refraction have restrictions documented in the
[Texture](../13_Textures/MaterialTextures.md) and
[Blend Mode](../11_BlendModes/MaterialBlendModes.md) guides.

## Tutorial 3: Masked foliage cutout

**Goal:** Render hard-edged leaf transparency.

1. Set Surface domain, Masked blend and DefaultLit shading.
2. Add a Texture Sample for the foliage texture and connect the appropriate
   alpha channel (or a dedicated mask sample) to OpacityMask, input 7.
3. Connect the leaf colour to BaseColor, input 0.
4. Set Opacity Mask Clip to a threshold suited to the mask.
5. Save, compile and inspect leaf edges at multiple distances.

Masked rendering discards a fragment when mask value is strictly less than
the threshold. It does not create fractional transparency. Texture color-space
and import settings must be confirmed for the actual source asset.

## Tutorial 4: Unlit emissive surface

**Goal:** Display a colour without DefaultLit shading.

1. Set Surface domain, Opaque blend and Unlit shading.
2. Add a Constant3Vector or Vector Parameter.
3. Connect it to EmissiveColor, input 5.
4. Save, compile and inspect in the viewport.

Unlit's forward shader uses EmissiveColor as the colour source. Do not rely on
BaseColor to tint the unlit result in the current inspected path.

## Tutorial 5: Post-process tint

**Goal:** Produce a simple fullscreen tint.

1. Create a graph material and set Domain to PostProcess.
2. Add a `SceneTexture` expression set to the scene input supported by the
   graph descriptor, or use Post Process Input 0 where exposed by the graph.
3. Combine the sampled color with a tint using supported math nodes.
4. Connect the result to EmissiveColor, input 5.
5. Choose BeforeTonemapping or AfterTonemapping and a priority.
6. Save and add the material to a post-process volume; check the effect's
   weight and execution location.

The renderer's fullscreen path and ordering behavior are source-confirmed,
but this exact tutorial has not been run. Verify available SceneTexture IDs
and sampling restrictions in the current editor build.

## Verification checklist

For each recipe, record:

* Engine commit and working-tree status.
* Exact material settings and node properties.
* Screenshot or capture of graph and rendered result.
* Compiler diagnostics and pass selection.
* Save/reopen persistence result.
* Mesh, camera, light and renderer conditions for the rendered comparison.

## Automated evidence for the five acceptance recipes

The renderer suite has fixtures related to several tutorial goals. These
fixtures exercise selected engine paths; none creates the tutorial asset in
the editor, saves and reopens it, or verifies the exact recipe graph.

| Recipe | Existing automated fixture | Evidence limit |
| --- | --- | --- |
| Opaque dielectric | `A compiled material's base colour reaches the G-buffer` | Checks G-buffer base colour, not final physically based lighting against a reference |
| Translucent water starting point | `Translucency blends over the opaque scene`; `Refraction shifts what is seen through the surface` | Refraction fixture uses PixelOffset; it does not exercise this SceneDepth-driven water graph |
| Masked foliage cutout | `A masked material with Opacity Mask 0 writes nothing` | Checks mask discard, not foliage texture import or editor persistence |
| Unlit emissive surface | `Translucency blends over the opaque scene`; `Additive adds and Modulate multiplies` use the test helper that sets Unlit and connects EmissiveColor | Exercises emissive output in blend fixtures, not a standalone Unlit tutorial scene or editor persistence |
| Post-process tint | `A post-process material after tone mapping inverts the image`; `Post-process materials run in priority order` | Checks the fullscreen pass and ordering, not this exact tint graph or editor persistence |

The `[vulkan][render]` selection passed in this documentation increment
(193 assertions across 17 cases); the focused translucency/post-process
selection passed 105 assertions across 8 cases. These results do not change
the editor-verification state: all five acceptance recipes, and the other 20
recipes, still require editor build, save, reopen and render evidence.

## Tutorial 6: UV tiling

1. Create a Surface/Opaque/DefaultLit graph material.
2. Leave `TextureCoordinate.index` at 0 to use mesh UV0. In the current
   renderer path, indices 1–7 start at zero unless a connected `CustomUV`
   output generates those coordinates.
3. Set U Tiling and V Tiling to `4`.
4. Connect Texture Coordinate to a Texture Sample's UV input.
5. Connect its RGB output to BaseColor and save.

This multiplies the selected shader-context UV slot by the requested tiling.
The current surface mesh format supplies UV0 only; use a connected CustomUV
output to generate another slot rather than expecting an additional imported
mesh channel.

## Tutorial 7: Animated panner

1. Add `TextureCoordinate`, `Panner`, and `TextureSample`.
2. Connect Texture Coordinate to Panner Coordinate (0).
3. Set Speed X/Y to `0.1` and `0.0`; leave Time unconnected to use scene time.
4. Connect Panner output to the sample UVs and sample RGB to BaseColor.
5. Save, compile and check the moving preview in a running scene.

Movement and animation time are source-described; visual playback is untested.

## Tutorial 8: Fresnel edge blend

1. Add two Constant3Vector nodes for the base and edge colours.
2. Add Fresnel with Exponent `5` and Base Reflect Fraction `0.04`.
3. Connect the colors to Lerp A/B and Fresnel to Lerp Alpha.
4. Connect Lerp to BaseColor.
5. Save and inspect under a view where grazing angles are visible.

Fresnel returns its base-reflect value facing the camera and approaches 1 at
grazing angles. This recipe blends BaseColor; it does not add emission.

## Tutorial 9: Vertex-colour tint

1. Add VertexColor and a Constant3Vector tint.
2. Connect VertexColor RGB to Multiply A and tint to Multiply B.
3. Connect Multiply to BaseColor.
4. Use a mesh with non-white vertex colours, then save and preview.

If the mesh has no authored vertex colours, the result may not show the
intended tint.

## Tutorial 10: Height-derived normal

1. Add TextureObject for a height texture and `NormalFromHeight`.
2. Connect the object to required HeightMap input (0).
3. Set Intensity (1), and optionally connect UVs (2).
4. Connect NormalFromHeight output to Material Output Normal (8).
5. Save and inspect a mesh with suitable UVs and height contrast.

The node samples the R channel and is pixel-only. The shader helper returns a
flat tangent normal for a degenerate screen-space UV derivative.

## Tutorial 11: Parallax UVs

1. Add TextureObject for a height map and Parallax Occlusion Mapping.
2. Connect it to required HeightmapTexture (0); set HeightRatio, MinSteps,
   MaxSteps and the channel.
3. Connect a TextureCoordinate to POM UVs (4).
4. Connect POM ParallaxUVs output (0) to the UV input of every texture sample
   that should share the displacement.
5. Optionally connect POM output (1) to PixelDepthOffset (16); save and inspect.

The POM helper ray-marches the height field and can be costly. This recipe is
not visually validated and should not be used as a performance claim.

## Tutorial 12: Clear Coat

1. Set Surface/Opaque/ClearCoat.
2. Connect a base colour to BaseColor and scalar roughness to Roughness.
3. Connect a scalar coat amount to CustomData0 (12).
4. Connect a scalar coat roughness to CustomData1 (13).
5. Save, compile and compare against DefaultLit using the same scene lighting.

The ClearCoat shader branch clamps coat amount and coat roughness. The
comparison is not captured in this documentation increment.

## Tutorial 13: Subsurface response

1. Set Surface/Opaque/Subsurface.
2. Connect a base colour to BaseColor (0).
3. Connect a coloured vector to SubsurfaceColor (11).
4. Set Opacity (6) to control the implemented wrap/back-transmission terms.
5. Save and inspect with a backlit object.

This shader branch is not a full volumetric scattering simulation.

## Tutorial 14: Two-sided foliage

1. Set Surface/Masked/TwoSidedFoliage and enable Two Sided.
2. Connect the leaf texture's color to BaseColor and cutout alpha to OpacityMask.
3. Connect a foliage tint to SubsurfaceColor (11).
4. Set the mask threshold and save.
5. Inspect front and back faces and compare silhouettes in the shadow/depth
   paths.

The Two Sided setting affects rasterization/normal handling separately from
the TwoSidedFoliage lighting model.

## Tutorial 15: Static switch

1. Add `StaticSwitchParameter` and connect two same-typed expressions to its
   True and False inputs.
2. Set its default and parameter metadata.
3. Connect the selected output to BaseColor.
4. Save/compile the parent; create an instance and toggle the switch if the
   instance editor exposes it.
5. Confirm that the override creates or selects a matching shader permutation.

The compiler emits only the chosen branch. Instance UI and permutation
behavior must be verified before treating this as a completed tutorial.

## Tutorial 16: Texture parameter

1. Add `TextureSampleParameter2D` and assign a 2D asset.
2. Set parameter name, group and sampler properties.
3. Connect RGB to BaseColor.
4. Save, compile, open a graph instance and verify the parameter is listed.
5. Set an override, save/reopen, and confirm the override persists.

Parent and instance rendering need an interactive verification run.

## Tutorial 17: Texture object and size

1. Add TextureObject and TextureProperty.
2. Connect the TextureObject output to TextureProperty's required Texture pin.
3. Choose `TextureSize` or `TexelSize`.
4. Connect the Float2 result to an appropriate Float2-capable graph input.

TextureProperty requires Texture2D; it does not sample a color.

## Tutorial 18: Vector-space transform

1. Add a Constant3Vector representing a direction.
2. Add Transform, connect the vector to its required Input.
3. Choose Source and Destination spaces.
4. Connect the result to a compatible Float3 input, then save and compile.

Use TransformPosition instead when the value includes position/translation.
The rendered result is not validated by this recipe.

## Tutorial 19: World-position offset

1. Create a Surface material.
2. Add a small Constant3Vector offset such as `(0,0,1)`.
3. Connect it to WorldPositionOffset (10).
4. Save, compile and inspect mesh silhouette and shadow/depth behavior.

The value is interpreted in world units. This recipe does not validate
consistency among every render pass.

## Tutorial 20: Pixel-depth offset from parallax

1. Follow the POM setup in Tutorial 11.
2. Connect POM output `PixelDepthOffset` to Material Output input 16.
3. Use a modest HeightRatio and inspect depth interactions against nearby
   geometry.
4. Compare with the same material with the connection removed.

Do not assume the offset changes every renderer pass identically; confirm the
generated pass behavior.

## Tutorial 21: Scene-depth-driven opacity

1. Set Surface/Translucent/DefaultLit.
2. Add SceneDepth and RemapValueRange.
3. Map a chosen view-depth interval into an opacity interval using
   InputLow/InputHigh and TargetLow/TargetHigh.
4. Connect the remap result to Opacity (6) and a water/transparent colour to
   BaseColor (0).
5. Save and inspect in front of opaque geometry.

This is a simple depth response, not a validated intersection or soft
particle solution.

## Tutorial 22: Scene-colour offset

1. Set Surface/Translucent.
2. Add SceneColor and connect a Float2 offset to OffsetFraction.
3. Connect SceneColor output to an appropriate color-combination graph.
4. Save and inspect with opaque background geometry.

SceneColor reads the opaque scene-colour copy; it does not include arbitrary
previous translucent draws.

## Tutorial 23: Named reroute

1. Add NamedRerouteDeclaration and give it a unique `name`.
2. Connect a numeric value to its input.
3. Add NamedRerouteUsage with exactly the same `name`.
4. Connect the usage output into the desired graph branch.
5. Save and compile; check for a missing-declaration diagnostic if names differ.

Matching is based on the name in the current graph; avoid duplicate
declaration names.

## Tutorial 24: Custom GLSL expression

1. Add Custom and select its output type.
2. Name its numeric inputs in the `inputs` comma-separated property.
3. Write a GLSL body that returns the selected output type.
4. Connect each input in declared order and connect Custom output to a numeric
   material input.
5. Compile and read shaderc diagnostics carefully.

Custom source is inserted into generated GLSL and is not sandboxed. This
recipe is not a security or correctness validation.

## Tutorial 25: Post-process priority

1. Create two PostProcess graph materials with distinct EmissiveColor results.
2. Set different locations or priorities in the settings.
3. Add both to the same post-process volume and adjust its weight.
4. Save and inspect order at BeforeTonemapping and AfterTonemapping.
5. Record the renderer target and priority ordering with a screenshot.

The source filters by location and stable-sorts ascending priority. Visual
ordering, equal-priority behavior and volume setup are not tested here.

## Per-tutorial evidence queue

The table makes the missing verification specific to each recipe. None of the
observations below is inferred from a similar tutorial or from a node's
registration. For every row, the full acceptance loop remains: create the
graph in the editor, compile it, save, close/reopen, then render the stated
case and capture the graph/settings and result.

| # | Recipe | Required in-editor observation after save/reopen |
| ---: | --- | --- |
| 1 | Opaque dielectric | Lit BaseColor/Roughness result on the chosen preview mesh; record lighting and numeric roughness. |
| 2 | Translucent water starting point | SceneDepth-driven opacity and refraction against opaque geometry; record blend, refraction method and lighting mode. |
| 3 | Masked foliage cutout | Alpha cutout and mask threshold on the actual leaf texture; inspect edge stability at more than one view distance. |
| 4 | Unlit emissive surface | Confirm the visible result comes from EmissiveColor and does not depend on DefaultLit BaseColor shading. |
| 5 | Post-process tint | Confirm PostProcess Input 0 is sampled and the tint runs at the selected location; record volume weight and priority. |
| 6 | UV tiling | Confirm surface UV0 or a connected CustomUV output supplies the intended coordinates, then check tiling. |
| 7 | Animated panner | Observe motion over multiple frames and record the time/speed setup; static preview is insufficient. |
| 8 | Fresnel edge blend | Compare face-on and grazing angles under fixed lighting to confirm the edge color transition. |
| 9 | Vertex-colour tint | Record the mesh's authored vertex colors and confirm the RGB multiply affects the rendered base color. |
| 10 | Height-derived normal | Confirm the generated tangent-space normal on a UV-mapped mesh; include the height texture and intensity. |
| 11 | Parallax UVs | Compare displaced texture detail with baseline UVs and record MinSteps/MaxSteps/HeightRatio. |
| 12 | Clear Coat | Compare the same scene/material with and without CustomData0/1 and capture both values and renders. |
| 13 | Subsurface response | Inspect a backlit object and record the material's Opacity/SubsurfaceColor; do not describe it as volumetric scattering. |
| 14 | Two-sided foliage | Inspect front and back faces, masked silhouette, and shadow/depth behavior with Two Sided enabled. |
| 15 | Static switch | Toggle the instance override, save/reopen, and confirm the selected branch and matching shader permutation. |
| 16 | Texture parameter | Replace the parameter on an instance, save/reopen it, and confirm the changed texture is bound in the preview/scene. |
| 17 | Texture object and size | Check TextureSize and TexelSize against the selected asset's actual dimensions. |
| 18 | Vector-space transform | Record source/destination basis and compare against a known vector; test TransformPosition separately if translation matters. |
| 19 | World-position offset | Inspect silhouette and shadow/depth consistency with the same small offset across relevant passes. |
| 20 | Pixel-depth offset from parallax | Compare depth interaction with the output disconnected and connected; record height-ratio and scene conditions. |
| 21 | Scene-depth-driven opacity | Inspect opacity response with multiple opaque object depths; distinguish depth mapping from soft-particle intersection. |
| 22 | Scene-colour offset | Inspect the offset lookup against opaque background geometry and verify it does not depend on previous translucent draws. |
| 23 | Named reroute | Confirm the usage reads the intended same-scope declaration; capture the missing-name diagnostic as a negative case. |
| 24 | Custom GLSL expression | Record the exact input/output signature, generated compiler result and one invalid-type diagnostic; inspect output numerically. |
| 25 | Post-process priority | Compare two active materials at each location, including equal priority; record weight, order and target. |

## Verification queue

All 25 recipes above remain source-grounded documentation drafts, not
verified tutorials. For each, record graph settings, node properties,
compiler output, save/reopen behavior, rendered result, engine revision and
capture. Do not mark the tutorial complete until those artifacts are reviewed.
