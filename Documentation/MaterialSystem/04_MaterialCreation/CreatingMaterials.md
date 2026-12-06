---
title: Creating Materials
description: Create graph materials, legacy materials and generated materials in Luma.
slug: /materials/creating
category: Materials
sidebar_position: 4
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Creating Materials

## Choose an authoring path

Luma currently supports more than one material representation. For new
node-graph authoring, create a graph material or use the Code Editor's Python
material generator. The Content Browser also has a texture-set generator that
creates the older fixed-input material format. Use the representation that the
consumer/editor path expects; do not identify it by extension alone.

| Workflow | Result | Best fit |
| --- | --- | --- |
| Create graph material in the editor | `GraphMaterial` with native Material Output | Editable node graphs, graph compiler, graph settings |
| Generate through Python | Graph asset through editor command bridge | Reproducible scripted node construction and setting setup |
| Create material from textures | Legacy fixed-input material assembled by texture-role heuristics | Existing fixed input material workflow |
| Create material instance | The inspected Content Browser callback creates a legacy `MaterialInstance`; graph instances are a separate type | Reuse fixed-input material values with overrides; do not assume the generic menu creates a graph instance |

## Create a graph material in the editor

The Content Browser's graph-material creation path requests
`M_NewMaterial` under the selected project content folder. If that path is
already occupied by a material or instance, the editor appends `_1`, `_2` and
so on. It creates a default `GraphMaterial`, names it from the resolved asset
path, saves the graph asset, rescans the asset registry and opens the Material
Graph Editor.

1. Select a folder inside the project content root.
2. Invoke the material-creation action.
3. Confirm the new graph asset appears and opens.
4. Configure domain, blend mode and shading model before wiring conditional
   output pins.
5. Add nodes from the graph palette and connect the Material Output.
6. Save and compile/preview separately.

The current source does not establish a name-entry dialog for this graph
creation action; it uses the fixed base name and unique suffix policy.
`GraphMaterial::MakeDefault()` includes BaseColor and Roughness parameter
nodes connected to Material Output; it is a usable starter graph rather than
an empty node canvas.

## Create a graph material with Python

Use the Code Editor with `from luma.materials import create`, set any
non-default settings, construct nodes and links, then call `save()`. The
editor-side handler constructs and serializes the native graph asset and
refreshes the asset browser. See the detailed
[Python material generation reference](../19_Python/PythonMaterialGeneration.md).

Prefer a project virtual path such as
`/Game/Materials/Water/M_Ocean`. Parent folders are created by the native
graph save path when necessary. Use a unique material subfolder if the
project's asset organization expects one material per folder.

## Create a material instance

The current Content Browser `Material Instance` callback constructs the
legacy fixed-input `MaterialInstance` type, stores it through the legacy
`MaterialLibrary::SetInstance` path and saves the legacy `.lmatinst` schema.
The graph `MaterialInstanceEditor` and `GraphMaterialInstance` model are
separate; the inspected Content Browser callback does not construct that
graph-era type. No dedicated graph-instance creation callback was found in
this path.

Do not treat the generic instance menu as a graph-material instance creator.
The legacy loader reads `.lmat` through `MaterialSerializer`; its JSON reader
does not interpret the graph payload. A graph `.lmat` passed into this legacy
path can therefore be accepted as a legacy material with default fixed
inputs. This is derived from the loader/serializer path and has not been
confirmed by an interactive creation test. Verify the parent type and asset
format before relying on an instance created from a graph material.

## Generate a legacy material from textures

The Content Browser uses the clicked texture to propose a material name,
then collects likely related textures from the same folder using the inferred
name prefix. It passes those paths to `BuildMaterialFromTextures`, which
tokenizes asset names on underscore, hyphen, period and space and lets the
last recognized role token decide the map's role:

| Name token(s) | Legacy input / behavior |
| --- | --- |
| `diff`, `diffuse`, `albedo`, `basecolor`, `color`, `col` | Base Color, RGB |
| `nor`, `normal`, `nrm`, `normals` | Normal, RGB; `dx` or `directx` in the name sets flip-green |
| `rough`, `roughness` | Roughness, R |
| `metal`, `metallic`, `metalness` | Metallic, R |
| `ao`, `occlusion` | Ambient Occlusion, R |
| `arm`, `orm` | Packed AO/Roughness/Metallic from R/G/B |
| `emiss`, `emissive`, `emission` | Emissive Color, RGB |
| `opacity`, `mask`, `alpha` | Opacity Mask, R, and selects Masked blend mode |
| `spec`, `specular` | Specular, R |
| `gloss`, `glossiness` | Inverted Roughness, R, only when no Roughness or packed map is found |
| `cavity` | Cavity, R |
| `disp`, `displacement`, `height` | Height, R |
| `bump` | Bump, R |

Unknown names are reported as ignored. A gloss map is reported as redundant
when a Roughness or packed ORM/ARM map is present. The editor saves this
workflow as the legacy fixed-input `Material` format and opens its legacy
material panel. Token recognition is exact and case-insensitive after
delimiter splitting; arbitrary suffixes and partial-word matches are not
guaranteed.

The helper's mapping rules are in `MaterialFromTextures.cpp`; they are not
proof that every arbitrary naming convention is recognized. Review the
generated material and its input paths after creation. Existing assets should
not be overwritten while preparing documentation samples.

## Assign and verify

After save, confirm the asset is present in the Asset Browser. Open it in the
matching editor, compile or preview it, then assign it to the desired mesh
material slot or post-process volume. A successful JSON write is only the
persistence stage; it does not prove that the asset compiles or produces the
intended rendered result.

## Common failures

* **Created in the wrong folder:** verify the selected folder is within project
  content and inspect the resolved virtual path.
* **Existing material unexpectedly unchanged:** confirm the type/version and
  whether the workflow selected the legacy or graph library API.
* **Generated graph does not compile:** inspect settings-dependent pins and
  compiler diagnostics.
* **Asset not shown after save:** check native save logs, then rescan/refresh
  the Asset Registry and verify the on-disk location.
* **Texture material misses a map:** check the role-token heuristic and
  manually review its generated fixed inputs.
* **Graph instance was expected:** verify that the created asset is a
  `GraphMaterialInstance`; the inspected generic Content Browser callback
  currently routes through the legacy instance API.

## Source references

* `Editor/LumaEditor/EditorScreen.cpp` — `CreateMaterialAsset`,
  `CreateMaterialInstanceAsset`, `CreateMaterialFromTextures`
* `Editor/panels/ContentBrowser/src/ContentBrowser.cpp` — create-menu entries
* `Engine/Material/src/MaterialFromTextures.cpp`
* `Engine/Material/src/MaterialLibrary.cpp`
* `Engine/Material/src/GraphAssets.cpp`
* `Engine/Material/src/MaterialSerializer.cpp`
* `Engine/Material/src/MaterialInstanceSerializer.cpp`
* `Tests/Material/MaterialFromTexturesTests.cpp`
* `Tests/Editor/ContentBrowserTests.cpp`
* `Editor/CodeEditor/src/ScriptSystem.cpp`
