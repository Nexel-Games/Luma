---
title: Material Asset Format
description: JSON schemas, versions, serializers and validation boundaries for Luma material assets.
slug: /materials/asset-format
category: Materials
sidebar_position: 31
audience:
  - Developers
  - Engine Programmers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Asset Format

## Why extension alone is insufficient

The `.lmat` and `.lmatinst` extensions are shared by older fixed-input assets
and graph-era assets. The JSON root `type`, `version`, asset-library API and
serializer determine which representation can read a file. Never infer schema
from extension alone.

## Graph material `.lmat` v4

A graph material stores the root header, all nine native `MaterialSettings`
values, and a graph:

```json
{
  "version": 4,
  "type": "Material",
  "name": "M_Example",
  "settings": {
    "domain": "Surface",
    "blendMode": "Opaque",
    "shadingModel": "DefaultLit",
    "twoSided": false,
    "opacityMaskClip": 0.3333,
    "translucencyLighting": "SurfacePerPixel",
    "refraction": "None",
    "postProcessLocation": "BeforeTonemapping",
    "postProcessPriority": 0
  },
  "graph": {
    "outputNode": 1,
    "nextId": 2,
    "nodes": [],
    "links": []
  }
}
```

The abbreviated graph above is only a schema illustration, not a valid complete
material: the graph serializer requires a `nodes` array and graph construction
normally includes a Material Output node.

Each graph node has an integer `id`, string `type`, two-component `position`,
optional `comment`, and optional `properties` object. Property values use tagged
objects: `{"b": bool}`, `{"i": int}`, `{"f": number}`, `{"s": string}`, or
`{"v": [x,y,z,w]}`. The tag preserves kind through serialization.

Each connection stores a `from` pair `[nodeId, outputPinIndex]` and a `to` pair
`[nodeId, inputPinIndex]`. Optional comment boxes store position, size, text,
and color. The graph also records `outputNode` and `nextId`.

The serializer restores the designated output node before other nodes, which
allows custom/domain-specific output identity to be preserved. It rejects
invalid or duplicate node identifiers, missing node type, malformed property
values, malformed links, and links that `Graph::Connect` rejects. A malformed
or wrong-version file returns an error string.

Settings deserialization is more permissive than the Python API: missing or
invalid enum values fall back to the struct default, and numeric settings are
read using `SerialValue` conversions. Hand-editing JSON therefore bypasses the
strict Python validation contract.

## Graph material instance `.lmatinst`

`GraphMaterialInstance` stores a name, `parent`, an array of named `overrides`,
and optional top-level `twoSided` and `opacityMaskClip` settings. Every
override has `name`, `kind`, and a kind-specific value. Kinds are Scalar,
Vector, Texture, and StaticSwitch.

The current checkout's `GraphAssets.h` defines graph instance format version 4.
The source comment notes Phase-1 instance files were written as version 3 and
classifies anything below 4 as legacy. This needs to be read together with the
separate fixed-input instance serializer and the migration path. See
[Migration Notes](MaterialMigration.md). This fact is worktree-sensitive
because `GraphAssets.h` was modified after the recorded source commit.

For graph v4, `twoSided` and `opacityMaskClip` are optional top-level
properties. They are not nested in an `overrideSettings` object. The graph
instance serializer writes and reads the `overrides` array; the fixed-input
instance serializer instead expects an `overrides` object keyed by legacy
input names.

The graph loader skips entries with an empty name but preserves duplicate
non-empty names in array order; it does not normalize or validate uniqueness.
The helper API's name-based lookup/replacement behavior is described in
[Material Instances](../16_Instances/MaterialInstances.md).

## Material function `.lmatfunc` and parameter collection `.lmpc`

The current graph asset declarations assign version 1 to material functions
and parameter collections. Functions persist metadata (name, description,
category, palette exposure) and a graph. Collections persist named scalar and
vector definitions and their values. The `ParameterCollection::revision`
counter is not written to JSON; loading creates a fresh collection with its
default revision value. It is runtime update state, not persistent asset data.

A collection asset has this shape:

```json
{
  "version": 1,
  "type": "ParameterCollection",
  "name": "MPC_Wind",
  "scalars": [{"name": "Strength", "value": 0.5}],
  "vectors": [{"name": "Tint", "value": [1.0, 0.8, 0.6, 1.0]}]
}
```

Collection vector values are raw four-number arrays, unlike the tagged
`{"v":[...]}` objects used by graph node properties.

## Fixed-input material JSON

The legacy `MaterialSerializer` writes a JSON root with type `Material`, the
legacy format version, settings containing blend mode, shading model,
two-sided, and opacity-mask clip, plus an `inputs` object keyed by stable
parameter names. Input values include constants and texture settings such as
texture path, channel, tint, UV tiling/offset, strength, green flip, inversion,
and emissive intensity.

Older versions with a top-level `constants` object are read as legacy layouts.
The serializer maps known keys such as `baseColor`, `metallic`, `specular`,
`roughness`, `normal`, `emissive`, `ambientOcclusion`, and `opacityMask` into
the fixed input array. Numeric legacy blend mode values are reduced to Opaque
or Masked by the inspected reader.

## Fixed-input instance JSON

The legacy `MaterialInstanceSerializer` writes a root type
`MaterialInstance`, name, parent, `overrideSettings`, and an `overrides`
object. Only input indices whose override flags are set are emitted.
`overrideSettings` may contain `blendMode`, `twoSided`, and `opacityMaskClip`.
The remaining values are inherited at resolution time.

## Files and entry points

| Purpose | Source |
| --- | --- |
| Graph asset structs and versions | `Engine/Material/include/Luma/Material/GraphAssets.h` |
| Graph material/instance/functions/collection serialization | `Engine/Material/src/GraphAssets.cpp` |
| Legacy fixed-input material serialization | `Engine/Material/src/MaterialSerializer.cpp` |
| Legacy fixed-input instance serialization | `Engine/Material/src/MaterialInstanceSerializer.cpp` |
| Legacy JSON keys and input helper conversions | `Engine/Material/src/MaterialJson.cpp` |
| Asset cache and serializer selection | `Engine/Material/src/MaterialLibrary.cpp` |
| File and round-trip tests | `Tests/Material/MaterialAssetsV4Tests.cpp`, `Tests/Material/MaterialSerializerTests.cpp` |

## Persistence is not compilation

Successful JSON parsing and graph asset loading verify the serialized structure
only. They do not prove that every node identifier is registered, that pin
indices are semantically valid, or that generated shader code compiles. Those
checks occur in graph/compiler stages and must be investigated independently.

## Compatibility risks and open questions

1. Graph settings enum strings deserialize to defaults when unrecognized;
   loader warnings are not demonstrated for every bad value.
2. The graph serializers accept exactly the current versions: 4 for graph
   materials and graph instances, 1 for functions and parameter collections.
   `MaterialLibrary::LoadGraph` routes material/instance files with a probed
   version below 4 through the legacy loader and migration path; a version
   above 4 reaches the graph serializer and is rejected as unsupported.
   Phase-1 migration details and limits are in
   [Migration Notes](MaterialMigration.md).
3. Fixed and graph assets use separate library APIs. The legacy
   `MaterialLibrary::Load` selects the fixed serializer from `.lmat` and does
   not validate graph type/version before parsing; `MaterialSerializer`
   accepts a JSON object and reads matching legacy settings/inputs while
   ignoring an unrecognized `graph` payload. A graph `.lmat` read through that
   legacy path can therefore appear as a legacy material with default fixed
   inputs. The fixed-input instance serializer also accepts a JSON object
   without checking its `type` or `version`; when it reads a graph v4
   `.lmatinst`, it retains compatible `name`/`parent` fields but ignores the
   array of graph overrides and the graph format's top-level settings
   overrides. Use `GetGraphMaterial`/`GetGraphInstance` and matching graph
   save APIs for graph assets. The current Content Browser instance-creation
   caveat is described in
   [Creating Materials](../04_MaterialCreation/CreatingMaterials.md).
4. `LoadGraph`'s legacy dispatch is based on the probed version, not on the
   root `type`. A malformed/unreadable file still fails when the selected
   legacy loader parses it, but a structurally valid legacy-shaped JSON object
   may load as a default-valued fixed-input asset. Treat a successful load
   through the wrong API as no proof that the intended graph payload was
   accepted.

## Related documentation

* [System Architecture](../02_Architecture/MaterialSystemArchitecture.md)
* [Material Properties](../05_MaterialProperties/MaterialPropertiesReference.md)
* [Material Migration Notes](MaterialMigration.md)
