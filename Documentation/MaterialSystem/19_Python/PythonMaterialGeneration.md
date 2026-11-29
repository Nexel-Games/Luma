---
title: Python Material Generation
description: Create graph material assets from Python through Luma's built-in Code Editor.
slug: /materials/python
category: Materials
sidebar_position: 19
audience:
  - Python Material Authors
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Python Material Generation

## Scope

The built-in `luma.materials` API is an editor-side content-authoring bridge.
It does not execute in a packaged game runtime. The Python process builds a
JSON-lines command; the editor handles that command, constructs a native
`GraphMaterial`, saves it through `MaterialLibrary`, and refreshes the asset
browser. These are separate success boundaries.

The older user-facing guide remains at
[Python Material Generation](../../../docs/PYTHON_MATERIAL_GENERATION.md).
This page records the schema and native handoff in the material documentation
set.

## API surface

The inspected module exposes:

| API | Purpose |
| --- | --- |
| `luma.materials.create(path, **kwargs)` | Start a new material-generation object for a virtual asset path. |
| `luma.materials.load(path)` | Load a supported graph asset for editing through the API. |
| `luma.materials.generate(path, graph=None, name=None, settings=None)` | Convenience generation entry point. |
| `luma.materials.supported_settings()` | Return a copy of the supported setting schema and allowed values. |
| `luma.materials.SUPPORTED_SETTINGS` | Module-level setting schema. |
| `Material.add_node(expression_type, x, y, properties=None)` | Add a graph node and return its node ID. |
| `Material.connect(from_node, from_pin, to_node, to_pin)` | Add an output-to-input link. |
| `Material.set_settings(settings)` | Partially update material settings; omitted values keep defaults/current values. |
| `Material.save()` | Emit the material creation/update command for native editor handling. |

Node identifiers, property keys, pin ordering and defaults come from the
native expression registry. A successful Python call to `save()` reports
command emission; it does not itself prove the editor saved the asset or that
the graph compiles.

## Material settings

All nine supported native fields are accepted using the graph asset's
serialized names:

| Key | Python value | Valid values |
| --- | --- | --- |
| `domain` | string | `Surface`, `PostProcess` |
| `blendMode` | string | `Opaque`, `Masked`, `Translucent`, `Additive`, `Modulate` |
| `shadingModel` | string | `DefaultLit`, `Unlit`, `Subsurface`, `ClearCoat`, `TwoSidedFoliage` |
| `twoSided` | bool | `True`, `False` |
| `opacityMaskClip` | finite number | `0.0` through `1.0`, inclusive |
| `translucencyLighting` | string | `SurfacePerPixel`, `Unlit` |
| `refraction` | string | `None`, `IndexOfRefraction`, `PixelOffset` |
| `postProcessLocation` | string | `BeforeTonemapping`, `AfterTonemapping` |
| `postProcessPriority` | signed integer | signed 32-bit range |

The native C++ member names for the last two fields are `ppLocation` and
`ppPriority`; the Python/JSON names are intentionally longer. Enum values are
case-sensitive. Booleans are not accepted as numeric opacity-clip values.

The Python API rejects unsupported names, incorrect types, invalid enum
strings, non-finite values and out-of-range numbers with `TypeError` or
`ValueError`. The Code Editor displays Python execution errors in its output
surface. The editor-side handler validates incoming command settings again
before applying them. Native JSON deserialization is more permissive for
missing or invalid enum names and may use defaults; do not rely on that
fallback for authored scripts.

## Example: translucent water settings and graph

```python
from luma.materials import create

water = create("/Game/Materials/Water/M_Ocean")
water.set_settings({
    "domain": "Surface",
    "blendMode": "Translucent",
    "shadingModel": "DefaultLit",
    "refraction": "IndexOfRefraction",
    "translucencyLighting": "SurfacePerPixel",
})

depth = water.add_node("SceneDepth", -500, 140)
water_color = water.add_node("VectorParameter", -500, -120, {
    "name": "WaterColor",
    "default": [0.02, 0.18, 0.28, 1.0],
})
alpha = water.add_node("ScalarParameter", -500, 300, {
    "name": "Opacity",
    "default": 0.72,
})
output = 1  # The graph's native Material Output node.
water.connect(water_color, 0, output, 0)  # BaseColor
water.connect(alpha, 0, output, 6)       # Opacity
water.connect(depth, 0, output, 15)       # Refraction
water.save()
```

This is an authoring example, not evidence that these exact connected values
produce a desirable water image under every camera, mesh and renderer setup.
Compile the saved asset and inspect the scene. The SceneDepth and Refraction
pins require a translucent-family surface material; Refraction additionally
requires a non-`None` method.

## Other supported setups

* **Opaque PBR:** leave the default Surface/Opaque/DefaultLit settings; connect
  BaseColor, Metallic, Specular and Roughness as required.
* **Masked foliage:** set `blendMode` to `Masked`; connect the cutout value to
  Material Output input index 7 (`OpacityMask`). Configure the clip threshold
  only if the material needs a value other than the default `0.3333`.
* **Unlit emissive:** set `shadingModel` to `Unlit` and connect the desired
  output to EmissiveColor (index 5). In the current forward fragment shader,
  Unlit selects emissive as the color source.
* **Post-process:** set `domain` to `PostProcess`; use EmissiveColor as the
  post-process result. The Vulkan fullscreen fragment path exists, but
  scheduling/order settings require further renderer verification.

## Diagnostics and failure boundaries

| Boundary | What success proves | What it does not prove |
| --- | --- | --- |
| Python validation | Values match the API schema. | The editor accepted the command. |
| JSONL command emission | Python completed the material command. | The native asset was written. |
| Native command handling | A graph asset was assembled and submitted to the library. | Shader compilation succeeded. |
| `SaveGraphAsset` | Native graph JSON was serialized to the path. | The graph is valid for its selected settings. |
| Graph compilation | Translation and shader compile completed for tested stages/passes. | Final appearance or performance is correct for production. |
| Editor preview/runtime rendering | The tested configuration rendered in that context. | Identical behavior under other renderer conditions. |

Inspect Code Editor output and editor logs when a material is not visible.
Refresh the asset browser after native save. If the file exists but compilation
fails, inspect compiler diagnostics rather than rerunning generation blindly.
Use unique output paths or explicitly load an existing asset before changing
it; scripts that use exclusive file creation can intentionally refuse to
overwrite.

## Verification status

The repository includes tests for Python settings validation and command
payload generation, and graph-asset tests for settings round trips. Those
tests were previously run in the implementation task; they were not rerun as
part of this documentation research. A full interactive restart-and-reopen
test for the examples above is still unverified.

## Source references

* `Editor/CodeEditor/src/ScriptSystem.cpp`
* `Editor/LumaEditor/EditorScreen.cpp`
* `Engine/Material/src/GraphAssets.cpp`
* `Engine/Material/src/MaterialLibrary.cpp`
* `docs/PYTHON_MATERIAL_GENERATION.md`
* `Tests/CodeEditor/CodeEditorTests.cpp`
* `Tests/Material/MaterialAssetsV4Tests.cpp`
