---
title: Material Compatibility Matrix
description: Setting and output compatibility for the inspected graph compiler and renderer.
slug: /materials/compatibility
category: Materials
sidebar_position: 38
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Compatibility Matrix

## Evidence boundary

This matrix summarizes translator pin eligibility and pass selection in the
inspected source. “Accepted” means the translator allows the output for that
configuration; it does not prove a visible renderer effect. “Ignored” may
produce a warning when a link is present. PostProcess overrides the Surface
pin matrix.

## Surface output pins

| Output | Opaque | Masked | Translucent family | Notes |
| --- | --- | --- | --- | --- |
| BaseColor | Yes | Yes | Yes | Surface only; Unlit path does not use it as final colour. |
| Metallic | Yes | Yes | Yes | Ignored for Unlit. |
| Specular | Yes | Yes | Yes | Ignored for Unlit. |
| Roughness | Yes | Yes | Yes | Ignored for Unlit. |
| Anisotropy | Yes | Yes | Yes | Translator accepts; current lighting shader does not consume. |
| EmissiveColor | Yes | Yes | Yes | Unlit output and lit emission. |
| Opacity | No | No | Yes | Also enabled for Subsurface/TwoSidedFoliage; Modulate's forward output does not consume it. |
| OpacityMask | No | Yes | No | Used by Masked discard. |
| Normal | Yes | Yes | Yes | Ignored for Unlit. |
| Tangent | Yes | Yes | Yes | Accepted but current lighting shaders do not consume. |
| WorldPositionOffset | Yes | Yes | Yes | Vertex-stage path; verify generated pass effects. |
| SubsurfaceColor | Model-dependent | Model-dependent | Model-dependent | Enabled for Subsurface and TwoSidedFoliage. |
| CustomData0/1 | Model-dependent | Model-dependent | Model-dependent | Enabled for ClearCoat. |
| AmbientOcclusion | Yes | Yes | Yes | Ignored for Unlit. |
| Refraction | No | No | Conditional | Requires a translucent-family mode and non-None method; the Modulate fragment branch ignores it. |
| PixelDepthOffset | Yes | Yes | Yes | Exact pass effect requires generated-shader verification. |
| CustomUV0–7 | Connected outputs | Connected outputs | Connected outputs | Vertex stage; only emitted as needed. |

Blend families: Translucent, Additive and Modulate. Individual pin details
and exact diagnostics are in
[Material Output](../09_MaterialOutput/MaterialOutputReference.md).

## Exact Surface shading-model eligibility

The compiler's `PinUsed` predicate applies shading-model eligibility after
the domain check and before compiling a connected Material Output input. The
following table separates translator acceptance from blend-mode conditions:

| Surface shading model | BaseColor, Metallic, Specular, Roughness, Anisotropy, Normal, Tangent, AmbientOcclusion | SubsurfaceColor | CustomData0/1 | Opacity when Opaque/Masked | Opacity in translucent family |
| --- | --- | --- | --- | --- | --- |
| DefaultLit | Accepted | Ignored | Ignored | Ignored | Accepted |
| Unlit | Ignored | Ignored | Ignored | Ignored | Accepted |
| Subsurface | Accepted | Accepted | Ignored | Accepted | Accepted |
| ClearCoat | Accepted | Ignored | Accepted | Ignored | Accepted |
| TwoSidedFoliage | Accepted | Accepted | Ignored | Accepted | Accepted |

This table applies to the five shading-model enum values recognized by the
translator. For every Surface shading model, `EmissiveColor`,
`WorldPositionOffset`, `PixelDepthOffset`, and connected `CustomUV0`–`CustomUV7`
are eligible. `OpacityMask` is eligible only for Masked blend mode regardless
of shading model. `Refraction` is eligible only for Translucent, Additive, or
Modulate blend mode and a refraction method other than `None`. A linked
ineligible input is retained in the graph and produces the translator warning
`Pin <name> is ignored for <reason>`.

PostProcess short-circuits the Surface rules: it accepts only `EmissiveColor`.
Consequently, a Surface attribute that is otherwise accepted for a shading
model is still ignored in PostProcess.

The table records translator input eligibility only. It does not assert that
every accepted field is consumed by every generated pass or by the current
lighting implementation; for example, Anisotropy and Tangent are accepted for
lit shading models but are not consumed by the inspected Vulkan lighting path.
In addition, the forward Modulate branch takes precedence over its refraction
branch and emits the material color without using Opacity. The GPU pipeline
nevertheless disables fixed-function blending when Refraction is configured,
so Modulate no longer multiplies the destination even though its shader does
not sample Scene Color. See the
[output-pass details](../09_MaterialOutput/MaterialOutputReference.md) for
the exact branch behavior.

## Existing test evidence

The following test cases exercise representative parts of the matrix. Their
presence is not evidence that every shading-model/blend/refraction
combination has been tested; the full matrix remains source-derived.

| Test case | Evidence provided | Boundary |
| --- | --- | --- |
| `A linked pin the shading model ignores is a warning` (`[compiler]`) | Unlit with a linked Roughness input produces no translation error, emits a warning and has no compiled Roughness output | One ignored PBR pin; does not test all disabled-pin reasons |
| `A masked material with Opacity Mask 0 writes nothing` (`[vulkan][render]`) | Masked blend selects a depth pass and zero mask removes the rendered pixel | Does not cover every mask threshold or shading model |
| `Subsurface transmits light from behind` (`[vulkan][render][shading]`) | SubsurfaceColor and Opacity affect the measured result under back lighting | One lighting setup and one material fixture |
| `Clear coat adds a second highlight` (`[vulkan][render][shading]`) | ClearCoat CustomData0/1 change the rendered highlight relative to DefaultLit | Does not establish all ClearCoat parameter ranges |
| `Two-sided foliage shows its transmission colour from behind` (`[vulkan][render][shading]`) | SubsurfaceColor influences the foliage transmission result | Does not exhaustively vary rasterizer TwoSided |

## Shading-model eligibility highlights

| Shading model | Special output fields | Behavior |
| --- | --- | --- |
| DefaultLit | General lit fields | Shared GGX lighting path. |
| Unlit | EmissiveColor | BaseColor and PBR fields are disabled/ignored by translator; forward result selects emission. |
| Subsurface | SubsurfaceColor, Opacity | Wrapped diffuse and back-transmission branch. |
| ClearCoat | CustomData0, CustomData1 | Secondary coat BRDF lobe. |
| TwoSidedFoliage | SubsurfaceColor, Opacity | Back-facing diffuse transmission; rasterizer two-sided flag remains separate. |

## Domain and passes

| Domain | Pass path | Material Output |
| --- | --- | --- |
| Surface + Opaque/Masked | GBuffer, depth-only, selection mask | Surface fields conditioned by blend/shading model |
| Surface + Translucent/Additive/Modulate | Forward, selection mask | Translucent-family fields and optional refraction |
| PostProcess | Fullscreen post-process | EmissiveColor only |

## SceneTexture access and test boundaries

The `SceneTexture` descriptor is listed in the editor's Post Process category,
but that category does not express its full compiler eligibility. The
translator accepts it in PostProcess for every ID, and in Surface
Translucent/Additive/Modulate only for SceneColor and SceneDepth (IDs 0 and
1). Surface Opaque/Masked and other Surface configurations reject it. The
separate `SceneColor` expression is Surface translucent-family only; it is not
a PostProcess input.

| SceneTexture IDs | PostProcess | Surface Translucent/Additive/Modulate | Surface Opaque/Masked |
| --- | --- | --- | --- |
| 0 SceneColor, 1 SceneDepth | Accepted | Accepted | Rejected |
| 2 WorldNormal through 8 PostProcessInput0 | Accepted | Rejected | Rejected |

These are compiler eligibility rules, not a guarantee that every buffer is
populated identically by every pass or backend. The Vulkan decode and
attachment mapping are listed in the [node reference](../08_Nodes/MaterialNodeReference.md).

| Test | What it exercises | What remains unverified |
| --- | --- | --- |
| `Every catalogue expression compiles to its expected type and frequency` (`[compiler][expr]`) | Compiles SceneTexture output 0 with default ID 0 in PostProcess | Other IDs and Size/InvSize outputs |
| `Every expression compiles to valid GLSL in every pass of its domains` (`[compiler][coverage]`) | Attempts default ID 0 in Surface/Opaque, Surface/Masked, Surface/Translucent and PostProcess variants; successful pass source is submitted to shaderc | It requires each expression to compile somewhere, not in every configuration; ID 1 and other ID permutations are not covered |
| `A post-process material after tone mapping inverts the image` and `Post-process materials run in priority order` (`[vulkan][render][postprocess]`) | Rendered sampling of PostProcessInput0 (ID 8) | GBuffer IDs 2–7, SceneDepth/SceneColor decode, and the two auxiliary outputs |

The existing evidence therefore exercises SceneTexture ID 0 in both
PostProcess and Surface/Translucent compiler configurations, and ID 8 in
renderer fixtures, but does not validate all nine buffer decodes. Treat the
other IDs and dimension outputs as source-derived until dedicated tests cover
them.

## Material asset family

| Concern | Legacy fixed-input | Graph-based |
| --- | --- | --- |
| Main asset type | `Material` | `GraphMaterial` |
| Instance type | `MaterialInstance` | `GraphMaterialInstance` |
| Serializer/API | Legacy material serializer and library entry | Graph assets and graph library APIs |
| Settings schema | Blend, shading, two-sided, opacity clip | Nine graph material settings |
| Node graph | Not represented by the fixed-input schema | Serialized graph nodes, links and comments |

| Graph feature | Current inspected status |
| --- | --- |
| Material functions | Function graphs are inlined by the compiler; direct/indirect recursion and depth greater than 16 are rejected. |
| Parameter collections | Scalar/vector values feed the preshader; focused compiler tests verify value reevaluation without changing the shader fingerprint. Interactive multi-material refresh remains unverified. |
| Graph instance inheritance | The editor model and scene bridge resolve leaf-to-root chains up to 16 links; nearest named override wins. Bridge tests cover parameter-block updates and static-switch shader-set sharing. |
| Instance static switches | Applied before translation; different selected branches can produce different shader fingerprints. Instances with an identical switch set can share a compiled shader set. |
| Instance scalar/vector values | Evaluated through the preshader and uploaded as a parameter block when shader source is unchanged. |
| Instance texture values | Replace the texture path associated with the compiled texture parameter; GPU binding refresh is separate from shader compilation. |
| Instance `twoSided` / opacity clip | Collected leaf-first and passed to GPU material state; may update without SPIR-V recompilation when the source fingerprint is unchanged. |

Extensions are shared across generations; inspect `version`, `type`, and
loader route. See [Asset Format](MaterialAssetFormat.md).

## Open cells

The matrix does not enumerate every expression-node stage restriction,
texture dimensionality/resource combination, static parameter permutation
behavior, function recursion, target-format fallback or serialized
malformed-input behavior. SceneTexture's nine IDs are mapped in the node
reference, but dedicated renderer coverage for every ID is still missing.
The exact shading-model eligibility table above is source-derived, not an
exhaustive combination test. Those remaining areas stay open until tests and
source traces are recorded. See the
[coverage matrix](MaterialDocumentationCoverage.md).

## Source references

* `Engine/Material/Compiler/src/Translator.cpp` (`PinUsed`, `IsVertexPin`,
  and `Translator::Finish`)
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Material/Compiler/src/Expressions/Utility.cpp`
* `Engine/Material/Graph/src/Expressions/UtilityFunctionsOutput.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`
* `Engine/Rendering/Vulkan/shaders/material_params.glsl`
* `Tests/Material/CompilerCoreTests.cpp`
* `Tests/Material/CompileCoverageTests.cpp`
* `Tests/Rendering/MaterialRenderTests.cpp`
