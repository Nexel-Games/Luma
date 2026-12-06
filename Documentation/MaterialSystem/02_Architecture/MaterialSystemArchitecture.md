---
title: Material System Architecture
description: Core material data types, asset loading, resolution and persistence.
slug: /materials/architecture
category: Materials
sidebar_position: 2
audience:
  - Developers
  - Rendering Engineers
  - Engine Programmers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material System Architecture

## Scope and implementation status

This article documents the core material data structures, asset-library
loading, fixed-input material resolution, graph-asset caching and file
persistence visible in the current source checkout. Shader and renderer
internals are documented only after their separate source trace; this article
does not imply that a graph asset which serializes successfully is necessarily
valid shader input.

**Status: Source confirmed.** Tests exist for the resolution and serialization
behaviors described below. The full suite was not rerun as part of this
documentation pass.

## Two material representations coexist

### Fixed-input representation

`Luma::Material::Material` contains a `name`, `MaterialSettings`, and a fixed
array of `MaterialInput` values indexed by `MaterialParameter`. Each input
contains a constant, an optional virtual texture path, texture channel, tint,
UV tiling/offset, inversion, normal/height/bump strength, green-channel flip,
and emissive intensity.

`MaterialInstance` stores a parent path, a Boolean override flag per
`MaterialParameter`, input values, and optional overrides for `twoSided`,
`opacityMaskClip`, and `blendMode`.

### Graph representation

`GraphMaterial` contains a name, `MaterialSettings`, and a
`MaterialGraph::Graph`. `GraphMaterialInstance` contains a parent path and a
list of named parameter overrides with kinds Scalar, Vector, Texture, or
StaticSwitch. It can optionally override `twoSided` and `opacityMaskClip`.

`MaterialFunction` stores a graph and metadata. `ParameterCollection` stores
named scalar and vector values plus a revision counter. These are graph-era
assets managed in a separate map inside `MaterialLibrary`.

| Type | Primary use | Parent/graph data |
| --- | --- | --- |
| `Material` | Legacy fixed-input material representation | Fixed indexed inputs; no graph |
| `MaterialInstance` | Legacy fixed-input instance | Parent path and indexed input overrides |
| `GraphMaterial` | Node graph material | Settings and graph |
| `GraphMaterialInstance` | Graph-based instance | Parent path and named overrides |
| `MaterialFunction` | Reusable graph | Graph and function metadata |
| `ParameterCollection` | Shared named values | Scalar/vector collections |

## Material settings and input defaults

The settings defaults are Surface, Opaque, DefaultLit, one-sided,
`opacityMaskClip = 0.3333`, SurfacePerPixel translucency lighting, no
refraction, BeforeTonemapping, and post-process priority 0.

Fixed-input defaults are defined separately. Base Color is `(0.82, 0.82,
0.85, 1)`, Metallic is `0`, Specular is `0.5`, Roughness is `0.5`, Normal is
`(0, 0, 1)`, Emissive Color is zero, Ambient Occlusion is `1`, Opacity Mask is
`1`, Cavity is `1`, and Height/Bump constants are zero. The Height input's
`normalStrength` starts at `0.05`. Scalar texture inputs default to the R
channel. These are defaults of the legacy fixed-input `Material` structure;
they are not promises about every node default in a graph material.

## MaterialLibrary ownership and maps

`MaterialLibrary` borrows an `AssetPathResolver&`; it does not own the resolver.
It maintains separate maps for fixed entries (`Material` or
`MaterialInstance`) and graph entries (`GraphMaterial`,
`GraphMaterialInstance`, `MaterialFunction`, or `ParameterCollection`). The
library owns cached in-memory asset values in those maps.

The public API distinguishes:

* `GetMaterial`, `GetInstance`, and `Resolve` for the fixed-input family.
* `GetGraphMaterial`, `GetGraphInstance`, `GetFunction`, and `GetCollection`
  for graph-era assets.
* `SetMaterial` / `SetInstance` versus `SetGraphMaterial` /
  `SetGraphInstance` / `SetFunction` / `SetCollection`.
* `Save` versus `SaveGraphAsset`.

Using the wrong getter for a file representation can yield a null result even
when the path exists. The library's in-memory `std::variant` discriminant and
serializer determine the recognized asset type.

## Asset paths and default material

Material paths are virtual paths such as `/Game/Materials/M_Wood`. The
`AssetPathResolver` maps those paths to files under configured game or engine
roots. An empty fixed-material path is normalized to
`/Engine/Materials/DefaultMaterial`.

The fixed-input library uses a built-in `Material::MakeDefault()` if engine
content is not mounted or the default asset cannot be read. Other malformed or
missing fixed material files fail to load and are cached as missing until
reload. The library emits a user-facing warning for an unreadable material.

## Fixed-input instance resolution

`MaterialLibrary::Resolve` traverses an instance's parent links until it
reaches a `Material`. It detects cycles and chains deeper than 16, and treats
missing parents as failures. Those cases discard the broken chain and resolve
the engine Default Material, with a warning emitted once per warning key.

On a valid chain, the root material supplies settings and inputs. Overrides are
then applied from the instance nearest the root toward the leaf, so a child
value wins over a parent instance's value. The legacy instance can override
only the settings explicitly represented by its optional fields; graph-era
instance settings are a distinct, narrower structure.

After applying overrides, the resolver checks each non-empty texture path. A
missing texture is cleared so the corresponding input constant is used. This
is a fallback, not an indication that the texture was repaired or imported.

Resolved materials are cached with a chain key based on versions of the
participating assets and a texture epoch. Editing an asset bumps its version.
Texture invalidation increments the epoch so dependent resolutions are
recomputed.

## Graph asset loading and save behavior

Graph assets are loaded lazily by `LoadGraph<T>`. A serializer failure results
in a user warning and a null pointer. The graph cache is separate from the
fixed-input cache.

`SetGraphMaterial` and related setters replace an in-memory graph entry, mark
it dirty, and bump its version. `SaveGraphAsset` chooses the extension from the
stored variant, resolves an existing file or constructs a project/engine file
path, creates parent directories, and writes through `GraphAssetSerializer`.
On successful serialization it clears the dirty flag. This documents native
file output only; it is not proof of shader compilation success.

The graph library can enumerate direct and transitive dependents of a graph
asset. The documented dependent categories include function calls, parameter
collections, textures, and instance parents. These relationships are used by
editor preview/thumbnail refresh paths, but exact refresh scheduling belongs in
the editor guide.

## Reload and dirty data

For fixed assets, `Reload` and `Revert` have explicit behavior in the library.
Graph assets are evicted from the graph cache on reload and lazily reread on
their next getter call. A graph entry with unsaved edits is retained and a
warning is issued instead of discarding those changes. Save clears the dirty
state only after successful file writing.

## Thread-safety

No synchronization primitives are visible around the library maps in
`MaterialLibrary`. This is not sufficient to conclude that all callers are
single-threaded; call-site and renderer-thread ownership still needs a
dedicated audit. **Thread-safety status: Unverified.** Do not call the library
concurrently based on this documentation.

## Simplified data flow

```mermaid
flowchart LR
    P[Virtual asset path] --> R[AssetPathResolver]
    R -->|fixed format| L[MaterialLibrary fixed cache]
    R -->|graph format| G[MaterialLibrary graph cache]
    L --> F[MaterialSerializer / MaterialInstanceSerializer]
    G --> GA[GraphAssetSerializer]
    L --> M[Fixed-input resolution]
    G --> C[Graph compiler]
```

The arrow from graph cache to compiler is a subsystem boundary, not a claim
that every graph asset is automatically compiled on load.

<!-- LUMA_VISUAL
id: MAT-ARCH-001
type: diagram
status: source-derived
file: Documentation/MaterialSystem/Visuals/Diagrams/MAT-ARCH-001.svg
title: Material asset ownership and representation
description: Class/data-flow diagram distinguishing legacy fixed-input assets
  from graph-era assets, showing MaterialLibrary's separate caches, borrowed
  AssetPathResolver, serializers, and graph compiler boundary.
capture_instructions:
  - Review each box and relationship against Material.h, MaterialInstance.h, GraphAssets.h and MaterialLibrary.h.
  - Show ownership only where source confirms it.
  - Label resolver thread safety unverified rather than inventing a thread model.
annotations:
  - AssetPathResolver is borrowed
  - Fixed-entry map
  - Graph-entry map
  - Legacy serializers
  - Graph serializer
  - Compiler boundary
alt: Diagram contrasting fixed-input and graph-era material assets and their library caches.
caption: Material data representations and library ownership.
documentation_location: 02_Architecture/MaterialSystemArchitecture.md
required_material: none
required_project: source checkout at documented commit
viewport_configuration: not applicable
node_selection: not applicable
capture_status: source-derived SVG created; review pending
-->

![Diagram contrasting fixed-input and graph-era material assets and their library caches](../Visuals/Diagrams/MAT-ARCH-001.svg)

*Figure 2.1 — Source-derived asset representation diagram; review pending.*

## Source references

* `Engine/Material/include/Luma/Material/Material.h`
* `Engine/Material/include/Luma/Material/MaterialInstance.h`
* `Engine/Material/include/Luma/Material/GraphAssets.h`
* `Engine/Material/include/Luma/Material/MaterialLibrary.h`
* `Engine/Material/src/MaterialLibrary.cpp`
* `Engine/Material/src/MaterialTypes.cpp`
