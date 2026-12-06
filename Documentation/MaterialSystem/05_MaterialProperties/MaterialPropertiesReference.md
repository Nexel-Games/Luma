---
title: Material Properties Reference
description: Native material settings, identifiers, defaults and serialization.
slug: /materials/properties
category: Materials
sidebar_position: 5
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Properties Reference

## Scope

This reference covers the nine fields in `MaterialSettings` as inspected in
the current checkout. It distinguishes stored values from behavior verified in
the translator, pass assembler, editor, graph serializer, and Python bridge.
Other input-level properties on the legacy `MaterialInput` type are not
`MaterialSettings`; see [Architecture](../02_Architecture/MaterialSystemArchitecture.md).

**Status: Source confirmed.** Graph v4 persistence is covered by
`MaterialAssetsV4Tests.cpp`; Python validation and command emission are covered
by Code Editor tests in the inspected checkout. UI availability depends on
the selected setting and editor variant.

## Settings table

| Display name | Python / JSON key | Native member | Type | Default | Accepted values |
| --- | --- | --- | --- | --- | --- |
| Material Domain | `domain` | `domain` | `MaterialDomain` enum | `Surface` | `Surface`, `PostProcess` |
| Blend Mode | `blendMode` | `blendMode` | `BlendMode` enum | `Opaque` | `Opaque`, `Masked`, `Translucent`, `Additive`, `Modulate` |
| Shading Model | `shadingModel` | `shadingModel` | `ShadingModel` enum | `DefaultLit` | `DefaultLit`, `Unlit`, `Subsurface`, `ClearCoat`, `TwoSidedFoliage` |
| Two Sided | `twoSided` | `twoSided` | `bool` | `false` | `true`, `false` |
| Opacity Mask Clip | `opacityMaskClip` | `opacityMaskClip` | `f32` | `0.3333` | Python API validates finite `0.0`–`1.0` |
| Translucency Lighting Mode | `translucencyLighting` | `translucencyLighting` | `TranslucencyLighting` enum | `SurfacePerPixel` | `SurfacePerPixel`, `Unlit` |
| Refraction Method | `refraction` | `refraction` | `RefractionMethod` enum | `None` | `None`, `IndexOfRefraction`, `PixelOffset` |
| Post Process Location | `postProcessLocation` | `ppLocation` | `PostProcessLocation` enum | `BeforeTonemapping` | `BeforeTonemapping`, `AfterTonemapping` |
| Post Process Priority | `postProcessPriority` | `ppPriority` | `i32` | `0` | Signed 32-bit integer |

Names and enumerators are case-sensitive. `postProcessLocation` maps to the
short native member `ppLocation`; `postProcessPriority` maps to `ppPriority`.
The graph asset JSON uses the public long-form keys.

## Domain

`Surface` is the standard surface material domain. `PostProcess` selects a
post-process compilation pass and limits Material Output usage to
`EmissiveColor` in the translator. Scene Texture expressions also accept the
post-process domain for reading scene buffers.

`Decal` is not present in the inspected `MaterialDomain` enum. This does not
rule out unrelated decal rendering elsewhere in the engine; it means a decal
material domain is unsupported by this settings structure.

## Blend mode

The enum has five values. Compiler pass assembly selects a post-process pass
for PostProcess domain regardless of blend mode. For Surface domain, the
translucent-family values Translucent, Additive, and Modulate use the forward
and selection-mask pass pair; Opaque and Masked use GBuffer, depth-only, and
selection-mask passes.

The translator enables the Opacity pin for translucent-family modes and for
Subsurface/TwoSidedFoliage shading models. It enables OpacityMask only for
Masked mode. Refraction is available only for translucent-family modes when
the refraction method is not None. See
[Blend Modes](../11_BlendModes/MaterialBlendModes.md) and the
[Compatibility Matrix](../Appendices/MaterialCompatibilityMatrix.md) for
source-derived compositing and pass behavior.

## Shading model

The supported enum values are DefaultLit, Unlit, Subsurface, ClearCoat, and
TwoSidedFoliage. The translator's pin-availability rules show that
SubsurfaceColor is accepted by Subsurface and TwoSidedFoliage, while CustomData0
and CustomData1 are accepted by ClearCoat. This proves input eligibility, not
the complete physical lighting equation or a feature's visual quality. See
[Material Shading Models](../12_ShadingModels/MaterialShadingModels.md) for
shader-side details.

## Two-sided flag

`twoSided` is persisted in graph v4 settings and can be overridden by both
legacy fixed instances and graph instances. In the inspected Vulkan path,
two-sided materials disable culling and back-facing pixel setup flips the
world normal. See
[Material Rendering Integration](../21_Rendering/MaterialRenderingIntegration.md).

## Opacity mask clip

The threshold is an `f32` with native default `0.3333`. The Python API rejects
non-numeric, Boolean, non-finite, or out-of-range values and accepts only
`0.0 <= value <= 1.0`. Native graph deserialization reads a floating value;
it is not equivalent to the Python API's validation. Existing malformed hand
edited assets may therefore bypass Python-side checks.

The threshold is meaningful with Masked blending and the OpacityMask output.
The fragment template discards when `opacityMask < opacityMaskClip`; equality
survives. See [Blend Modes](../11_BlendModes/MaterialBlendModes.md).

## Translucency lighting and refraction

Translucency lighting accepts SurfacePerPixel and Unlit. Refraction accepts
None, IndexOfRefraction, and PixelOffset. The Material Graph Editor exposes
these controls for the Translucent, Additive, and Modulate blend family in the
current checkout. The refraction enum alone does not make the Refraction pin
available: the compiler requires a translucent-family blend mode and a
non-None method. The forward shader's scene-colour composition is described
in [Blend Modes](../11_BlendModes/MaterialBlendModes.md).

## Post-process location and priority

Post-process location selects BeforeTonemapping or AfterTonemapping.
Post-process priority is an `i32`, and the type comment states materials run
in ascending priority. The graph editor shows both controls only while the
material domain is PostProcess. The Vulkan renderer filters post-process
materials by location, drops non-positive weights, clamps remaining weights
to at most `1.0`, and stable-sorts each location group by ascending priority.
Before-tonemapping materials run on the HDR lighting target; after-tonemapping
materials run after the tone-map composite when it is available. If the
composite target is unavailable, the renderer uses its light-accumulation
target fallback. This ordering is source-confirmed; an interactive visual
verification remains outstanding.

## Serialization and validation differences

Graph material v4 serialization writes all nine setting keys and reads them
back. The Python bridge validates names, JSON value types, enum values, and
supported numeric ranges before the editor applies settings to the graph asset.
The editor validates the command again before saving. Older fixed-input
`MaterialSerializer` has a smaller settings set: blend mode, shading model,
two-sided, and opacity mask clip. Legacy `MaterialInstanceSerializer` allows
optional blend mode, two-sided, and clip overrides. Do not treat those older
schemas as the complete graph-era schema.

The native graph settings reader uses defaults when it encounters absent or
unrecognized enum strings. That behavior differs from strict Python API
validation. Loading a hand-authored file with an invalid enum is not evidence
that Python accepts it.

## Python API and default preservation

Call `material.set_settings({...})` to partially update settings. Unspecified
fields remain at native defaults. `luma.materials.supported_settings()` and
`luma.materials.SUPPORTED_SETTINGS` expose types, valid enum values, and the
Python numeric ranges. Invalid settings raise `TypeError` or `ValueError`,
which are reported as Python execution errors in the Code Editor.

The Code Editor bridge does not compile a graph as part of the `save()` request.
Successful script execution means a material-generation command was emitted;
editor command handling and asset save have their own diagnostics. Open and
compile the saved graph to validate its graph connections and selected settings.
See [Python Material Generation](../../../docs/PYTHON_MATERIAL_GENERATION.md).

## Source references

* `Engine/Material/include/Luma/Material/Material.h` — authoritative struct
  defaults.
* `Engine/Material/include/Luma/Material/MaterialTypes.h` — enums.
* `Engine/Material/src/GraphAssets.cpp` — graph v4 settings JSON mapping.
* `Engine/Material/Compiler/src/Translator.cpp` — settings-dependent pins.
* `Engine/Material/Compiler/src/PassAssembly.cpp` — pass choice.
* `Editor/MaterialEditors/src/MaterialGraphEditor.cpp` — graph editor controls.
* `Editor/CodeEditor/src/ScriptSystem.cpp` — Python schema and validation.
* `Editor/LumaEditor/EditorScreen.cpp` — native command validation and save.

## Visual specification

<!-- LUMA_VISUAL
id: MAT-PROPERTIES-001
type: screenshot
status: required
file: Documentation/MaterialSystem/Visuals/Screenshots/MAT-PROPERTIES-001.webp
title: Material settings for surface and post-process
description: Two screenshots or one annotated comparison showing all available
  graph-material settings for a Surface material and for a PostProcess material.
capture_instructions:
  - Open a saved graph material in the Material Graph Editor.
  - Capture Surface with Translucent mode to show translucency controls.
  - Capture PostProcess domain to show location and priority controls.
  - Include visible setting labels and values; do not imply controls are active when hidden.
annotations:
  - Domain
  - Blend Mode
  - Shading Model
  - Two Sided
  - Opacity Mask Clip
  - Translucency Lighting and Refraction
  - Post Process Location and Priority
alt: Comparison of the graph Material Editor settings shown for surface and post-process materials.
caption: Settings controls are conditional on the selected domain and blend family.
documentation_location: 05_MaterialProperties/MaterialPropertiesReference.md
required_material: one Surface/Translucent graph material and one PostProcess graph material
required_project: isolated documentation project
viewport_configuration: standard Material Editor settings panel
node_selection: none
capture_status: specification only
-->

![Comparison of the graph Material Editor settings shown for surface and post-process materials](../Visuals/Screenshots/MAT-PROPERTIES-001.webp)

*Figure 5.1 — Conditional settings controls; capture is pending.*
