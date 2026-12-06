---
title: Material Parameters
description: Scalar, vector, texture and static parameter authoring in graph materials.
slug: /materials/parameters
category: Materials
sidebar_position: 15
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Parameters

## Parameter node types

The expression registry includes scalar, vector and texture parameter nodes.
Their identity is based on a parameter name, and the graph compiler collects
the parameters needed for the shader/material binding interface. A parameter
node can expose a default value and a grouping label. These labels support
organization; they do not themselves create a separate runtime namespace.

The type catalogue includes scalar/vector values, booleans and texture
objects. Refer to the node descriptor for each exact default, property key,
pin index and valid range.

## Naming

Use stable, descriptive names because overrides identify parameters by name.
The translator compares names exactly. A same-name declaration with a
different kind fails with `Parameter '<name>' is already a <kind> parameter
(node #<id>)`. Same-name scalar or vector declarations of the same kind share
one parameter binding; the first declaration supplies the collected metadata
and preshader default. Distinct casing is a distinct name in the current
translator implementation. Avoid duplicate names whose defaults or metadata
disagree, even when their kinds match.

Texture parameters are also checked against the declared parameter kind.
`StaticSwitchParameter` and `StaticBoolParameter` both register as Static
Switch parameters; the former selects one of two graph inputs, while the
latter produces a Bool value for a static-bool input. `StaticBool` is only a
compile-time constant and does not create an instance parameter.

The Scalar Parameter `sliderMin` and `sliderMax` values are editor metadata.
Equal limits disable the slider; they do not clamp the default or runtime
override. The compiler copies these values into `ParameterInfo` and evaluates
the parameter through the CPU preshader.

## Editor defaults

Selecting a parameter node reveals its descriptor-backed properties in the
Details panel. Editing a property changes the graph and triggers translation.
An unconnected scalar node input may use `in.<PinName>` as a node-level
constant override; this is distinct from a named ScalarParameter node.

## Instances and overrides

Graph material instances reference a parent graph material and can carry
Scalar, Vector, Texture and StaticSwitch overrides. The graph v4 serializer
round-trip test covers all four kinds plus `twoSided` and an absent
`opacityMaskClip`; bridge tests cover vector-value updates and static-switch
permutations. Nested graph-instance inheritance is described in
[Material Instances](../16_Instances/MaterialInstances.md). Legacy
`MaterialInstance` assets are a separate native type and should not be
assumed to share the graph instance's parameter schema.

## Parameter collections

`CollectionParameter` selects a `ParameterCollection` asset and a parameter
name. The compiler resolves the named scalar or vector through the material
library and adds it to the preshader collection-value inputs. Scalars compile
as Float1 and vectors as Float4, even though the registry descriptor declares
the node output as Float4; use a compatible numeric input and compile-check
the graph.

`MaterialLibrary::SetCollectionValue(path, name, vec4)` looks for an exact
name. For a scalar entry it stores `vec4.x`; for a vector entry it stores all
four lanes. A successful update increments the collection revision, while a
missing collection or name returns `false`. The scene bridge watches
revisions, re-evaluates the preshader parameter block and uploads the changed
values without recompiling. A removed collection follows the compile/error
path instead, retaining the last good shaders.

Collection lookups search scalar entries before vector entries. Keep names
unique across both lists; if a scalar and vector share a name, the scalar
entry wins both compiler lookup and `SetCollectionValue`.

Existing tests verify scalar value changes, revision increments, one
collection-driven parameter-block update without a compile, and an unchanged
revision producing no second update. A separate bridge case verifies two
materials initially read the same collection value. These tests do not verify
collection changes through an interactive editor or restart/reopen behavior.

The compiler reports `No Parameter Collection selected` for an empty asset
path, `Parameter Collection '<path>' was not found` when loading fails, and
`'<path>' has no parameter '<name>'` when the name is absent.

## Python generation

Use the corresponding node type and typed helper values in the Python
material API. Setting names, groups and defaults belong to node properties;
material settings such as Domain and Blend Mode belong to
`set_settings()`. These are independent layers.

## Parameter workflow

1. Create a typed parameter node.
2. Give it a stable name and optional group.
3. Set a meaningful default.
4. Connect it to the correct Material Output input.
5. Apply/save the parent graph.
6. Open a graph instance and verify the parameter appears before adding an
   override.
7. Save, reopen and confirm the override is retained.

Steps 6–7 are recommended verification; the full matrix for every parameter
type has not been run as part of this documentation increment.

## Source references

* `Engine/Material/Expressions/`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/Preshader.cpp`
* `Engine/Material/include/Luma/Material/GraphAssets.h`
* `Editor/MaterialEditors/src/MaterialGraphEditor.cpp`
* `Editor/MaterialEditors/src/MaterialInstanceEditor.cpp`
* `Editor/CodeEditor/src/ScriptSystem.cpp`
* `Tests/Material/PreshaderTests.cpp`
* `Tests/Material/MaterialAssetsV4Tests.cpp`
* `Tests/Editor/MaterialSceneBridgeTests.cpp`
