---
title: Material Instances
description: Parent resolution and override behavior in Luma's fixed-input and graph material systems.
slug: /materials/instances
category: Materials
sidebar_position: 16
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Instances

## There are two instance formats

The term *material instance* refers to two coexisting data models. They share
the `.lmatinst` extension but have different serializers and override
representations. Always identify the format version before inspecting an
instance.

| Property | Legacy `MaterialInstance` | Graph `GraphMaterialInstance` |
| --- | --- | --- |
| Parent | Virtual asset path | Virtual asset path |
| Parameter identity | Fixed `MaterialParameter` array index | Named override list |
| Override kinds | Whole `MaterialInput` per input | Scalar, Vector, Texture, StaticSwitch |
| Settings overrides | Blend mode, two-sided, opacity mask clip | Two-sided, opacity mask clip |
| Resolver API | `MaterialLibrary::Resolve` | `InstanceParameterModel` in the editor; `MaterialSceneBridge` at runtime |
| Serializer family | `MaterialInstanceSerializer` | `GraphAssetSerializer` |

Graph instances can name another graph instance as a parent, and the graph
scene bridge resolves those chains at runtime. The instance editor and the
scene bridge both impose a maximum depth of 16, but handle invalid chains
through different interfaces. The runtime resolution behavior below is
source-traced and covered by material bridge tests; rendered screenshots are
still outstanding.

## Legacy instance resolution

`MaterialLibrary::Resolve` walks `MaterialInstance::parent` links to a root
legacy `Material`. It detects cycles, missing parents, and parent depth greater
than 16. Each failure produces a user-facing warning and resolves to the engine
Default Material rather than hanging or applying a partial broken chain.

The root material provides starting settings and inputs. Overrides apply from
the instance closest to the root through to the leaf instance; child values
take precedence. The legacy instance model supports an optional blend mode,
two-sided flag, and opacity mask clip in addition to indexed input overrides.

For each texture reference in the resolved inputs, the library checks whether
the asset path resolves. A missing texture is cleared; its input constant then
acts as a fallback. This fallback does not edit the serialized instance.

Resolution is cached. Asset versions form a chain key, and texture invalidation
bumps a library-wide texture epoch. Editing an asset changes its version so a
later resolve recomputes the chain.

## Graph parameter overrides

`GraphMaterialInstance` stores:

* `parent`, a virtual material or instance path.
* A vector of named `ParameterOverride` values.
* Optional `twoSided` and `opacityMaskClip` setting overrides.

Each named override includes a kind tag and corresponding scalar, vector,
texture, or static-switch value. `Set` replaces an override with the same name;
`Remove` deletes an override with that name; `Find` performs a name lookup.
Override kind must match a parameter declaration for it to have the intended
effect. The editor displays controls for declarations discovered from the
root graph; stale or mismatched serialized entries are not necessarily
exposed as editable controls.

These helper methods compare the name as an exact, case-sensitive string.
`Set` replaces the first same-name entry regardless of kind, and does not
validate it against a material declaration. `Find` returns the first matching
entry; `Remove` erases all matching entries. Normal setter use keeps one
entry per name, but a hand-authored file can contain duplicates. Keep names
unique and use the declared parameter kind.

The graph serializer persists override entries and optional settings. It does
not persist un-overridden parent parameter values: those remain defined by the
parent graph/material.

## Graph parent resolution

The Material Instance Editor's parameter model follows `parent` links until
it finds a `GraphMaterial` or the engine Default Material. Parameter
declarations are compiled from the root graph. For each declaration, the
editor searches instance overrides starting at the selected leaf and walking
toward the root; the first matching name wins. This produces child-over-parent precedence. Enabling an override starts from the inherited
value; disabling it removes that instance's named override and displays the
inherited value again.

The scene bridge resolves the same hierarchy for rendering. It walks from
leaf to root, collecting each override name only once, so the first (closest
to the leaf) matching name wins. It also collects optional `twoSided` and
`opacityMaskClip` values with first-wins semantics. Empty path and the engine
Default Material path both resolve to `GraphMaterial::MakeDefault()`.
Otherwise the final path must load as a `GraphMaterial`.

The graph editor rejects setting a parent to the current instance, an
unrecognized parent path, or a chain that reaches the instance and would
create a cycle. Runtime resolution is defensive for already saved files:
missing/unloadable roots and chains that exceed the 16-step walk are reported
by the bridge as non-loadable and use the Default Material handle for the
scene slot. This bridge fallback does not rewrite the offending instance.

The instance editor's `RootMaterial()` also stops after 16 links. It returns
no root when it cannot reach a material/default in that bound, so parameter
groups may be empty even when the asset file itself deserializes.

## Parent validation and recovery

`MaterialLibrary::CanSetParent` in the legacy library rejects a missing parent,
self-parenting, and a chain that would introduce a cycle. The fixed resolver
also protects against cycles found in assets already saved to disk. Graph-era
validation is performed by `InstanceParameterModel::SetParent`; do not
confuse it with the legacy `CanSetParent` API.

When a legacy parent is missing or a cycle/depth limit is exceeded, resolution
falls back to `/Engine/Materials/DefaultMaterial`. Warnings are de-duplicated
by the library's warning keys. That is a runtime fallback, not an automatic
repair of the instance file.

## Creation, save, and persistence

The legacy library offers `CreateInMemoryInstance`, which avoids an existing
asset path by appending `_1`, `_2`, and so on. It marks the new instance dirty
and records its initial in-memory state so `Revert` can restore it before the
first successful save. `Save` writes the appropriate legacy extension and
clears dirty state only after the serializer succeeds.

Graph instances use `SetGraphInstance` and `SaveGraphAsset`; the library writes
the graph instance serializer's asset format and clears dirty state on
success. The editor parameter model and parent validation are source-traced
here; full creation dialogs, preview behavior and visual controls remain
outside the scope of this reference.

## Shader implications

Graph runtime resolution passes static-switch overrides to the translator
before shader generation. A different static-switch value can select a
different branch and shader fingerprint; bridge tests confirm two instances
with the same switch value share one compiled shader set.

Scalar/vector parameters are evaluated through the preshader. When the shader
fingerprint is unchanged, the bridge updates the parameter block without
recompiling shader source. A test exercises changing an instance's vector
override and confirms the renderer receives the new block without another
material compile. Texture override changes update texture bindings; settings
that affect pipeline state such as `twoSided` or `opacityMaskClip` can update
the material GPU record while retaining compiled pass binaries when the
fingerprint is unchanged.

This distinction is not “all overrides are compile-free”: static switches
affect shader source, while ordinary data parameters and resource bindings
can update separately. Parent graph or called-function version changes
invalidate the resolved material. The bridge hashes versions of recursively
called material functions (up to its depth bound) so function edits trigger
dependent material rebuilds.

### Override update matrix

| Override | Compiler/pipeline consequence | Evidence |
| --- | --- | --- |
| Scalar | Preshader/material parameter block update when shader source is unchanged | Bridge parameter evaluation path |
| Vector | Preshader/material parameter block update when shader source is unchanged | `[bridge][instance]` test updates a vector value without incrementing material compile count |
| Texture | Re-resolve and bind texture resource; shader can remain unchanged | `MaterialGpuCompile.cpp` texture-slot override path |
| StaticSwitch | Selects a compile-time branch and potentially a different fingerprint/permutation | `[bridge][compile]` test confirms same-switch instances share a set |
| `twoSided` | Pipeline/material state update may reuse existing SPIR-V | `PrepareGpuMaterial` state mapping and bridge same-fingerprint path |
| `opacityMaskClip` | Per-draw threshold update may reuse existing SPIR-V | Renderer state update path |

These are source and test observations for the graph bridge. They do not
cover every malformed override kind/name combination or every renderer
backend.

## Source references

* `Engine/Material/include/Luma/Material/MaterialInstance.h`
* `Engine/Material/include/Luma/Material/GraphAssets.h`
* `Engine/Material/include/Luma/Material/MaterialLibrary.h`
* `Engine/Material/src/MaterialLibrary.cpp`
* `Engine/Material/src/MaterialInstanceSerializer.cpp`
* `Engine/Material/src/GraphAssets.cpp`
* `Editor/MaterialEditors/src/InstanceParameters.cpp`
* `Editor/MaterialEditors/src/MaterialInstanceEditor.cpp`
* `Editor/MaterialBridge/src/MaterialSceneBridge.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Tests/Material/MaterialLibraryTests.cpp`
* `Tests/Material/MaterialAssetsV4Tests.cpp`
* `Tests/Editor/MaterialSceneBridgeTests.cpp`

## Visual specification

<!-- LUMA_VISUAL
id: MAT-INSTANCE-INHERIT-001
type: diagram
status: source-derived
file: Documentation/MaterialSystem/Visuals/Diagrams/MAT-INSTANCE-INHERIT-001.svg
title: Material instance inheritance and override precedence
description: Two-lane diagram comparing fixed-input and graph instances. Show
  root-to-leaf override precedence for the legacy resolver and leaf-to-root
  first-value-wins lookup for the graph instance scene bridge.
capture_instructions:
  - Review the legacy root/parent/child sequence and precedence against MaterialLibrary::Resolve.
  - Mark root defaults, parent override, and winning child override.
  - Show missing parent/cycle fallback to the engine default.
  - Keep graph instance lane visually separate and show its 16-link depth bound.
annotations:
  - Root material values
  - Parent override
  - Child override wins
  - Maximum chain depth 16
  - Default-material fallback
  - Graph override kinds
  - Leaf value wins over parent value
  - Static-switch shader permutation
alt: Diagram of material instance override precedence and failure fallback.
caption: Instance resolution differs between legacy and graph-era asset types.
documentation_location: 16_Instances/MaterialInstances.md
required_material: one root material and two linked legacy instances
required_project: isolated material test project
viewport_configuration: not applicable
node_selection: not applicable
capture_status: source-derived SVG created; review pending
-->

![Diagram of material instance override precedence and failure fallback](../Visuals/Diagrams/MAT-INSTANCE-INHERIT-001.svg)

*Figure 16.1 — Source-derived inheritance and fallback diagram; review pending.*
