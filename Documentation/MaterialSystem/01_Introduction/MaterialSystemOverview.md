---
title: Material System Overview
description: Beginner orientation to Luma material assets and their verified lifecycle.
slug: /materials/overview
category: Materials
sidebar_position: 1
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material System Overview

## What a material represents

A material is data that describes how a surface or post-process operation is
compiled and rendered. A texture is an image resource sampled by a material; a
shader is generated GPU program code; a material asset combines graph,
settings, parameter defaults, and references that are used to produce or select
shader programs.

This distinction is visible in the graph material data model:
`GraphMaterial` stores `MaterialSettings` and a `MaterialGraph::Graph`, whereas
texture references are properties of graph nodes and parameters. The earlier
fixed-input `Material` stores settings plus an array of `MaterialInput`
records. The two structures are not interchangeable C++ types.

## Material, texture, shader, and instance

| Concept | Luma representation | Responsibility |
| --- | --- | --- |
| Material | `Material` or `GraphMaterial` | Settings and surface input data or graph definition. |
| Texture | Asset referenced through a virtual asset path | Image data sampled by a material node or fixed input. |
| Generated shader | `MaterialCompiler::CompiledMaterial` and its pass source | Compiler output for renderer passes; not the authored material asset. |
| Material instance | `MaterialInstance` or `GraphMaterialInstance` | Parent reference plus allowed overrides. |

An instance is not a copy of the complete parent graph. The library resolves a
parent chain and overlays values that the instance format permits. Which
instance representation is being handled matters: the graph format uses named
parameter overrides, while the legacy representation uses indexed fixed
inputs. See [Material Instances](../16_Instances/MaterialInstances.md) and
[Material Asset Format](../Appendices/MaterialAssetFormat.md).

## What material settings control

The graph-era native settings currently include:

* Domain (`Surface` or `PostProcess`).
* Blend mode (`Opaque`, `Masked`, `Translucent`, `Additive`, or `Modulate`).
* Shading model (`DefaultLit`, `Unlit`, `Subsurface`, `ClearCoat`, or
  `TwoSidedFoliage`).
* Two-sided rendering flag.
* Opacity mask clip threshold.
* Translucency lighting mode.
* Refraction method.
* Post-process location and priority.

These settings are serialized in graph material assets. Their actual compiler
and renderer effects differ; settings should not be treated as independent
decorative metadata. For example, the translator chooses which Material Output
pins are meaningful from the settings, and pass assembly chooses a
post-process, forward, or deferred pass based on domain and blend mode. Refer
to [Material Properties](../05_MaterialProperties/MaterialPropertiesReference.md)
and the forthcoming compiler/rendering references.

## Graph authoring at a glance

In the graph workflow, nodes describe operations or values. Directed links
connect output pins to input pins. A graph output node provides material
attributes; compiler traversal starts from those output inputs that are
meaningful under the selected settings. The graph is serialized into the
material asset and can be reopened in the graph editor.

Do not infer that every visual connection is type-safe or semantically correct
from its appearance. The graph API, registry descriptors, translator and
generated GLSL each have distinct responsibilities. The pin reference and
node encyclopedia are being built from those sources, not from assumptions
based on another engine.

## Lifecycle in this checkout

The source confirms these broad stages; exact scheduling and resource details
are still being cross-checked against the renderer implementation.

```mermaid
flowchart TD
    A[Create or load material asset] --> B[Build/edit settings and graph]
    B --> C[Serialize to native asset format]
    C --> D[Load graph into material library]
    D --> E[Translate reachable graph inputs]
    E --> F[Assemble shader source for selected passes]
    F --> G[Compile and create GPU resources]
    G --> H[Bind material resources while rendering]
```

**Status: Source confirmed.** The diagram is deliberately not labelled as
end-to-end verified. Shader and renderer lifecycle details, error replacement,
cache behavior, and editor-thread handoff are tracked in the research ledger.

## Relationship between editor components

The asset browser discovers project assets. The graph Material Editor edits
graph assets through material editor/model components and a `MaterialLibrary`.
The older Material Editor and fixed material serializers remain in the
repository for the legacy representation and migration path. The Python
generator bridge creates graph-material commands from the Code Editor; the
editor consumes those commands, applies validated settings, then saves a graph
asset and refreshes the asset registry.

The [Python generation guide](../../../docs/PYTHON_MATERIAL_GENERATION.md)
covers this authoring path and its current constraints. Runtime material
resolution and rendering are not equivalent to executing the Python generator:
Python is an editor-side content-authoring workflow in this implementation.

## Beginner workflow

1. Open a Luma project and choose a project asset location for the material.
2. Create or generate a material asset. For Python, save a generator script
   under the project's `Assets/Scripts/Python` directory and run it in the Code
   Editor.
3. Configure domain, blend mode, shading model, and other supported settings
   before connecting setting-dependent outputs.
4. Add graph nodes, connect pins, and verify that output pins are available
   under the selected settings.
5. Save the material. The native graph serializer persists settings with the
   graph.
6. Reopen the asset and compile or preview it in the editor.
7. Assign the material or an instance to a mesh/material slot and verify it in
   the scene under the intended lights and render conditions.

The exact UI workflow, control semantics, and preview differences require the
dedicated editor guide; do not infer missing button behavior from this outline.

<!-- LUMA_VISUAL
id: MAT-LIFECYCLE-001
type: diagram
status: source-derived
file: Documentation/MaterialSystem/Visuals/Diagrams/MAT-LIFECYCLE-001.svg
title: Material authoring-to-render lifecycle
description: Source-backed flow from material creation and asset persistence
  through graph translation, pass assembly, shader compilation, GPU resource
  preparation and scene rendering. Distinguish confirmed transitions from
  transitions whose scheduling or ownership remains under investigation.
capture_instructions:
  - Review the source-derived SVG against the lifecycle implementation before publication.
  - Mark each edge as source-confirmed or execution-verified.
  - Include the two asset representations as separate input branches.
annotations:
  - Legacy fixed-input material
  - Graph material
  - Asset persistence
  - Graph translation
  - Shader compilation
  - GPU material binding
alt: Diagram of Luma material data flowing from authoring to scene rendering.
caption: Material lifecycle and verification boundaries.
documentation_location: 01_Introduction/MaterialSystemOverview.md
required_material: none
required_project: source checkout at documented commit
viewport_configuration: not applicable
node_selection: not applicable
capture_status: source-derived SVG created; review pending
-->

![Diagram of Luma material data flowing from authoring to scene rendering](../Visuals/Diagrams/MAT-LIFECYCLE-001.svg)

*Figure 1.1 — Source-derived material lifecycle diagram; review pending.*

## Further reading

* [System architecture](../02_Architecture/MaterialSystemArchitecture.md)
* [Material settings](../05_MaterialProperties/MaterialPropertiesReference.md)
* [Graph-era file format](../Appendices/MaterialAssetFormat.md)
* [Material research ledger](../Appendices/MaterialResearchLedger.md)
