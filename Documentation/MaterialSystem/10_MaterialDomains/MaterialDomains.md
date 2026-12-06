---
title: Material Domains
description: Surface and PostProcess graph material domains in the inspected Luma renderer.
slug: /materials/domains
category: Materials
sidebar_position: 10
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Domains

## Supported domains

The `MaterialDomain` enum exposes `Surface` and `PostProcess`. A decal domain
is not present in this settings structure. The existence of other decal
rendering features would not make them material domains.

## Surface

Surface materials are evaluated on mesh geometry. Opaque and Masked surfaces
produce GBuffer, depth-only and selection-mask passes. Translucent, Additive
and Modulate surfaces produce a forward and selection-mask pass. Surface
output eligibility also depends on the selected blend and shading models.

Surface shader inputs include per-object position/bounds, mesh UVs and vertex
colour, normals/tangent basis, camera data and screen coordinates. Post-process
scene buffers are available only under the specific blend/domain rules
documented in the [Output Reference](../09_MaterialOutput/MaterialOutputReference.md).

## PostProcess

PostProcess materials are rendered through a fullscreen triangle pipeline,
not per-mesh vertex input. The compiler creates one PostProcess pass, and the
translator uses only EmissiveColor as the material output. The renderer copies
the current post-process target to Post Process Input 0 before each material
and uses EmissiveColor as the replacement colour mixed with that input by the
volume weight.

Post-process materials are filtered by `BeforeTonemapping` or
`AfterTonemapping`, then stable-sorted by ascending integer priority within
each location. Before-tonemapping materials run on the HDR lighting target.
After-tonemapping materials run after the tone-map composite where available;
the renderer contains a fallback when that target is unavailable.

## Setting interactions and unsupported assumptions

Changing domain can alter output pin availability and shader pass selection.
PostProcess location and priority affect renderer scheduling; blend mode does
not choose Surface passes when the domain is PostProcess. Do not copy
Surface material examples into a PostProcess material without changing the
output graph.

The source confirms the compilation and Vulkan execution path for this domain,
but full interactive test coverage of location, priority ties, target fallback
and every Scene Texture ID has not been run for this documentation pass.

## Domain decision table

| Question | Surface | PostProcess |
| --- | --- | --- |
| What supplies a fragment? | A mesh draw and its selected mesh/material slot | A renderer-owned fullscreen triangle |
| Does the material need mesh UVs? | Not necessarily; TextureCoordinate defaults to UV0 | No mesh UV buffer; screen-space coordinates are the natural input |
| Which outputs can affect the final path? | Surface outputs admitted by the active blend/shading settings | EmissiveColor only |
| Which pass family is selected? | Deferred GBuffer/depth or forward, depending on blend | PostProcess |
| Can the material consume mesh vertex colour? | Yes, when the mesh provides it | No mesh vertex colour input is supplied |
| Is blend mode used for pass selection? | Yes | No; domain selection takes precedence |
| Are location and priority scheduling fields relevant? | No | Yes |
| Is SceneDepth available? | Only in the translucent family | Yes |
| Is the GBuffer SceneTexture family available? | No | Yes |

This table describes the inspected graph compiler and Vulkan renderer, not a
promise that other render backends implement the same contract.

## Surface domain decision path

1. Select Surface when the output belongs to a mesh or other surface draw.
2. Select the blend mode according to visibility semantics:
   * Opaque: the rasterized surface writes deferred material data.
   * Masked: the rasterized surface uses the opacity-mask discard test.
   * Translucent, Additive or Modulate: the renderer uses the forward surface
     path and consumes Opacity.
3. Select the shading model according to the lighting response. Unlit uses
   EmissiveColor as its colour; the other supported models use the fields
   appropriate to their branch.
4. Connect only the outputs relevant to that combination. A linked but
   disabled Material Output pin is warned about and ignored, not automatically
   coerced into an alternate output.
5. Test the same graph with a representative mesh and render path. A
   translation success does not prove a feature participates in GBuffer,
   forward, depth-only, shadow or selection passes.

Material features that require a particular pass should be checked at both
the graph and renderer boundaries. For example, connecting Opacity does not
make an Opaque surface translucent; setting Blend Mode to Translucent changes
the generated pass family and blend state.

## PostProcess domain decision path

1. Select PostProcess for an image-space operation after the scene has been
   rendered.
2. Choose BeforeTonemapping or AfterTonemapping and a priority. The renderer
   groups by location and stable-sorts ascending priority.
3. Use SceneTexture or screen-space coordinates to read inputs supported by
   that location and backend. The per-material Post Process Input 0 is the
   current target copy, not a fixed raw scene image.
4. Connect the result to EmissiveColor. Other Material Output links are
   ignored for this domain and can produce warnings.
5. Attach the material through a post-process volume and provide a positive
   weight. The renderer rejects non-positive weights and clamps accepted
   values to at most one.

The renderer copies the current target to Post Process Input 0 immediately
before each effect, then writes the weighted result. Therefore later effects
can observe earlier post-process results in the same execution group. This
does not imply that BeforeTonemapping and AfterTonemapping share the same
source target or color encoding. See
[Rendering Integration](../21_Rendering/MaterialRenderingIntegration.md) for
the exact copy, output alpha and refraction-pass boundaries.

## Texture and scene-data availability

`SceneDepth` is admitted for all PostProcess materials and for Surface
materials using Translucent, Additive or Modulate. In a Surface material, the
SceneTexture expression is more specific: only its SceneColor and SceneDepth
IDs are admitted for the translucent family; GBuffer IDs are PostProcess
only. `SceneColor` is a separate expression restricted to translucent-family
Surface materials. These rules are enforced by expression handlers and can
produce different diagnostics even when two nodes appear to read similar
screen data.

Mesh-derived values such as ObjectPosition, ObjectBounds, VertexColor and
VertexNormalWS should not be assumed meaningful in a fullscreen pass. The
PostProcess vertex shader constructs a fullscreen primitive and its varying
inputs; it does not draw the source mesh. Prefer screen UV, view size, scene
texture size and explicit scene-buffer nodes for image-space work.

## Debugging by symptom

| Symptom | Likely boundary | Check |
| --- | --- | --- |
| Surface opacity has no visible transparency | Output eligibility / pass state | Blend Mode must be Translucent, Additive or Modulate; Opaque ignores Opacity. |
| SceneDepth fails in an opaque material | Expression compatibility | Use a translucent-family Surface blend or PostProcess domain. |
| A GBuffer SceneTexture fails in a translucent Surface material | SceneTexture ID restriction | Only SceneColor/SceneDepth IDs are permitted for Surface translucency. |
| Post-process color appears unchanged | Volume/weight/scheduling | Confirm the material is attached, weight is positive, output is connected to EmissiveColor, and location is active. |
| A post-process material renders on meshes | Asset/settings route | Confirm the graph's domain and the renderer path; PostProcess uses fullscreen execution. |
| Surface output fields appear ignored | Pin-use rules or shading branch | Check the exact warning and selected shading model, blend mode and domain. |
| Output changes at the wrong stage | Scheduling | Check BeforeTonemapping versus AfterTonemapping and priority within that location. |

## Verification matrix

The following checks are appropriate for a future editor-level verification
run; they are not reported as completed tests in this guide.

| Case | Expected compiler path | Expected renderer observation |
| --- | --- | --- |
| Surface + Opaque + DefaultLit | GBuffer, depth-only and selection-mask passes | Lit mesh; opacity output is not used |
| Surface + Masked + DefaultLit | GBuffer, depth-only and selection-mask passes | Masked fragments are discarded below the configured clip value |
| Surface + Translucent + SceneDepth | Forward and selection-mask passes | Depth expression can affect an opacity or color graph |
| PostProcess + SceneDepth | Fullscreen post-process pass | Scene depth contributes to an image-space result |
| PostProcess + SceneTexture WorldNormal | Fullscreen post-process pass | GBuffer normal is sampled where the renderer provides it |
| PostProcess + linked BaseColor | PostProcess pass, with output warning | Only EmissiveColor affects the result |
| Before/AfterTonemapping pair | Separate scheduling groups | Each group executes at its selected renderer stage |

## Related settings

Domain is one of nine serialized graph material settings; it is not a
replacement for Blend Mode or Shading Model. The full setting schema and
enum values are listed in
[Material Properties](../05_MaterialProperties/MaterialPropertiesReference.md).
The exact output-pin diagnostics are indexed in
[Material Output](../09_MaterialOutput/MaterialOutputReference.md) and the
[Error Catalog](../Appendices/MaterialErrorCatalog.md).

## Source references

* `Engine/Material/include/Luma/Material/MaterialTypes.h`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Rendering/Vulkan/shaders/material_postprocess.frag`
* `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`
