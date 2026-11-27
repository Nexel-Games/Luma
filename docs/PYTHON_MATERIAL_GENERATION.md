# Luma Python Material Generation

Python is an editor-only material authoring tool. It is not part of the
packaged game runtime and is not a gameplay scripting backend.

## Running a generator

1. Open a `.py` file in the Luma Code Editor.
2. Save the file inside the project.
3. Use **Build** to run source validation.
4. Use **Run** to execute the material generator.
5. Generated `.lmat` assets are written into the project asset tree and refreshed
   in the native Material Editor and Asset Registry.

Do not open or run untrusted scripts. Execution uses an isolated worker process
with stdout/stderr capture and cooperative cancellation/timeout support.

## Creating a material

```python
from luma.materials import create

material = create("/Game/Materials/Water/M_Water")
material.set_settings({
    "domain": "Surface",
    "blendMode": "Translucent",
    "shadingModel": "DefaultLit",
    "twoSided": False,
    "opacityMaskClip": 0.3333,
    "translucencyLighting": "SurfacePerPixel",
    "refraction": "IndexOfRefraction",
})
base = material.add_node("VectorParameter", -320, -40, {
    "name": "BaseColor",
    "default": [0.04, 0.24, 0.55, 1.0],
})
rough = material.add_node("ScalarParameter", -320, 120, {
    "name": "Roughness",
    "default": 0.18,
})
material.connect(base, 0, 1, 0)
material.connect(rough, 0, 1, 3)
material.save()
```

The integer `1` in the example is the native Material Output node. The editor
writes the graph with its native v4 serializer, creates the `Water` folder if
needed, and refreshes the Asset Registry.
Settings are applied before the material is saved. The bridge checks for cycles
but does not compile the graph before saving, so open and compile the material
to catch invalid nodes, pin links, or setting-dependent input errors.

## Pearlescent ceramic example

`Templates/luma-pearlescent-ceramic-editor.py` builds the pearlescent graph
through the editor's `luma.materials` API. Copy it into the active project's
`Assets/Scripts/Python` folder, open it in the Code Editor, and use **Run**. The editor
serializes the graph as a native v4 `.lmat` in
`Assets/Materials/PearlescentCeramic` and refreshes the Asset Registry.
For scripts run from inside the project's `Assets` tree, the Code Editor also
sets `LUMA_PROJECT_ROOT` to that project root for scripts that write files
directly.

## Supported API

- `luma.materials.create(path, **kwargs)`
- `luma.materials.load(path)`
- `luma.materials.generate(path, graph=None, name=None, settings=None)`
- `luma.materials.supported_settings()` (also available as `SUPPORTED_SETTINGS`)
- `Material.add_node(expression_type, x, y, properties)`
- `Material.connect(from_node, from_pin, to_node, to_pin)`
- `Material.set_settings(settings)` (partial updates are supported)
- `Material.save()`

`supported_settings()` returns each setting's type and, for enum settings, its
valid values. The native settings schema is:

| Setting | Type / valid values |
| --- | --- |
| `domain` | `Surface`, `PostProcess` |
| `blendMode` | `Opaque`, `Masked`, `Translucent`, `Additive`, `Modulate` |
| `shadingModel` | `DefaultLit`, `Unlit`, `Subsurface`, `ClearCoat`, `TwoSidedFoliage` |
| `twoSided` | `bool` |
| `opacityMaskClip` | finite number from `0.0` to `1.0` |
| `translucencyLighting` | `SurfacePerPixel`, `Unlit` |
| `refraction` | `None`, `IndexOfRefraction`, `PixelOffset` |
| `postProcessLocation` | `BeforeTonemapping`, `AfterTonemapping` |
| `postProcessPriority` | signed 32-bit integer |

Enum values are case-sensitive and use the native serialized names. Invalid
keys, types, enum values, or numeric ranges raise `TypeError` or `ValueError`;
these exceptions appear in the Code Editor Output. The editor validates the
settings again before saving and reports rejected command data to its console.
Omitted settings retain the native defaults: Surface, Opaque, DefaultLit,
one-sided, opacity-mask clip `0.3333`, SurfacePerPixel, no refraction,
BeforeTonemapping, and priority `0`.

The Post Process domain is supported by the native material compiler and uses
the `EmissiveColor` output. Scene Texture nodes can read Scene Depth in
translucent surface materials or in post-process materials. Refraction requires
a translucent-family blend mode and a non-`None` refraction method. For example,
masked foliage should use `blendMode="Masked"` and connect its opacity to the
`OpacityMask` output; unlit emissive materials should use
`shadingModel="Unlit"`; post-process materials should set `domain="PostProcess"`.

Use node types and pin indices from the native `ExpressionRegistry`. Open and
compile generated materials in the editor to verify their graph connections.

## Troubleshooting

- If Python is unavailable, Run and Build report that the runtime could not be
  located. Standard CPython installation is required only outside bundled editor
  distributions.
- Syntax errors and runtime tracebacks appear in Output and Problems.
- Stop terminates the worker process and returns the editor to an idle state.
