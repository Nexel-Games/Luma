# STATUS — ProMesh (native polygon modelling)

Checkpoint for the ProMesh editor subsystem. This file is the honest source of
truth for what the current working tree implements; it must be updated whenever
a PM item changes status. Nothing marked Partial may be described as complete.

## Active task

ProMesh vertical slice: editable topology, primitives, selection, geometry
transforms, a first set of modelling operations, materials, native rendering,
serialization and static-mesh conversion. The remaining roadmap phases are
listed as Missing below rather than implemented as placeholders.

## Architecture

| Layer | Location |
|---|---|
| Editable mesh, adjacency, attributes, serialization | `Engine/ProMesh/include/Luma/ProMesh/EditableMesh.h`, `src/EditableMesh.cpp` |
| Primitive generators | `Engine/ProMesh/{include/Luma/ProMesh/Primitives.h,src/Primitives.cpp}` |
| Selection + modelling operations | `Engine/ProMesh/{include/Luma/ProMesh/Operations.h,src/Operations.cpp}` |
| Editable mesh -> `MeshData` render mesh | `Engine/ProMesh/{include/Luma/ProMesh/RenderMesh.h,src/RenderMesh.cpp}` |
| Ray/closest-point picking | `Engine/ProMesh/{include/Luma/ProMesh/Picking.h,src/Picking.cpp}` |
| Scene component | `Engine/Scene/include/Luma/Scene/Components.h` (`ProMeshComponent`) |
| Component serialization/reflection | `Engine/Scene/src/ComponentRegistry.cpp`, `src/ComponentReflection.cpp` |
| Renderer bridge (upload/update/instances) | `Editor/MaterialBridge/src/MaterialSceneBridge.cpp` |
| Contextual panel | `Editor/panels/ProMesh/{include/...,src/ProMesh.cpp}` |
| Mode, targeting, undo, overlays, conversion | `Editor/LumaEditor/EditorScreen.{h,cpp}` |
| Gizmo/pick routing | `Editor/panels/Viewport/src/Viewport.cpp`, `Editor/panels/PanelContext.h` |
| Tests | `Tests/ProMesh/ProMeshTests.cpp` (`[promesh]`) |

The editable mesh is the source of truth. The render mesh is derived per
revision (`EditableMesh::revision`), rebuilt by `MaterialSceneBridge::Sync` and
uploaded through `SceneRenderer::UploadMesh`/`UpdateDynamicMesh`. Actor
transforms remain separate from geometry transforms: geometry edits write
vertex positions in mesh space, the actor transform is untouched.

ProMesh is an editor mode (`LevelMode::ProMesh`, toolbar mode menu, Shift+3),
not a window or separate viewport. Entering the mode opens the `"promesh"` panel
docked to the far left of `"outliner"`; leaving closes it and keeps the geometry.
Outside ProMesh mode the panel is closed; actor selection/transform gizmo behave
as before.

## Status by roadmap phase

### Phase 01 — Editable mesh foundation

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-01-01 | Indexed polygon mesh (per-corner UV, material slot, smooth flag) | Done | `EditableMesh`; `[promesh]` round-trip test |
| PM-01-02 | Validation + automatic cleanup (degenerate faces, dead vertices) | Done | `Validate`, `Cleanup`; tests |
| PM-01-03 | Derived adjacency (edges by sorted pair, vertex/edge -> faces) | Done | `BuildAdjacency`; closed-cube edge test |
| PM-01-04 | Face normals/centres/areas, mesh bounds, triangle count | Done | `EditableMesh` API; tests |
| PM-01-05 | Revision counter for renderer cache invalidation | Done | `Touch()`/`revision`; bridge sync |
| PM-01-06 | Serialization round-trip with validation on read | Done | `SerializeEditableMesh`/`DeserializeEditableMesh`; corrupt payload test |
| PM-01-07 | Append/flip helpers for combiners | Done | `Append`/`FlipFaces` |

### Phase 02 — Primitives

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-02-01 | Box, Plane, Cylinder, Sphere, Cone, Torus, Capsule, Prism | Done | `[promesh]` "Every primitive generator..." |
| PM-02-02 | Level-prototyping shapes: Stairs, Ramp, Arch, Doorway, Window, Wall, Slab | Done | Same test (valid, min Y on ground with placement offset) |
| PM-02-03 | Custom polygon footprint, Empty mesh | Done | Rejects empty footprint; Empty yields no geometry |
| PM-02-04 | Parameter validation, defaults, descriptions, ground offset | Done | `DefaultPrimitiveParams`, `PrimitiveGroundOffset`; rejection test |
| PM-02-05 | Create primitive into the selected ProMesh actor (undoable) | Done | `CreateProMeshPrimitive` + history |
| PM-02-06 | Place new primitive at the cursor/view surface | Missing | Creates at actor origin; no surface placement/drop preview |

### Phase 03 — Selection

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-03-01 | Object / Vertex / Edge / Face selection modes | Done | `SelectionMode`, panel palette |
| PM-03-02 | Selection conversions (faces<->vertices<->edges) | Done | `Operations`; conversion test |
| PM-03-03 | Grow / shrink vertex selection | Done | `GrowVertices`/`ShrinkVertices`; test |
| PM-03-04 | Viewport picking (ray hit face, nearest vertex/edge on hit face) | Done | `RaycastMesh`; pick path in `EditorScreen::ProMeshPick` |
| PM-03-05 | Additive (Shift) and toggle pick | Done | Viewport routes `additive`; `ProMeshPick` |
| PM-03-06 | Select All / Clear Selection | Done | Panel buttons |
| PM-03-07 | Marquee / rectangle drag selection | Missing | Only click picking |
| PM-03-08 | Element highlight in viewport | Done | `BuildProMeshOverlays` (selected edges/vertices/face loops) |

### Phase 04 — Geometry transforms

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-04-01 | Move / Rotate / Scale on the selected elements | Done | `TransformVertices`; test |
| PM-04-02 | World-space gizmo at the selection pivot, applied to vertices only | Done | Synthetic pivot transform; `ProMeshGizmoDrag` |
| PM-04-03 | One undo step per drag, cancel restores snapshot | Done | `ProMeshBeginGizmo`/`ProMeshEndGizmo` + `EditorHistory` |
| PM-04-04 | Numeric entry / axis constraints / snapping | Missing | Gizmo snapping exists in `TransformGizmo`; no numeric-entry UI for geometry |
| PM-04-05 | Local/world orientation and pivot modes | Missing | Always median pivot, world axes |
| PM-04-06 | Object-mode transform of the whole mesh | Done | Empty vertex list means whole mesh |

### Phase 05 — Modelling operations

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-05-01 | Extrude faces | Done | `ExtrudeFaces`; test |
| PM-05-02 | Inset faces | Done | `InsetFaces`; test |
| PM-05-03 | Duplicate faces | Done | `DuplicateFaces` |
| PM-05-04 | Delete faces (+ orphan cleanup) | Done | `DeleteFaces`; test |
| PM-05-05 | Extrude edges | Partial | Operation exists; no panel tool wired |
| PM-05-06 | Weld / merge by distance | Done | `MergeByDistance`; test |
| PM-05-07 | Subdivide (per-face) | Done | `Subdivide`; test |
| PM-05-08 | Triangulate | Done | `Triangulate` |
| PM-05-09 | Fill holes | Done | `FillHoles` |
| PM-05-10 | Flip / recalculate normals | Done | `FlipNormals`, `RecalculateNormals` |
| PM-05-11 | Mesh cleanup operation | Done | `CleanupMesh`; degenerate-face test |
| PM-05-12 | Bevel edges | Missing | Deliberately not declared; no placeholder API |
| PM-05-13 | Loop cut / edge loops | Missing | Deliberately not declared |
| PM-05-14 | Bridge, chamfer, boolean, mirror, array modifiers | Missing | Not started |
| PM-05-15 | Interactive viewport preview with confirm/cancel for tools | Missing | Tools apply on Apply with numeric parameters (still validated + undoable) |

Every destructive operation returns an error string, restores the previous mesh
on failure, and records exactly one undo entry through `EditorScreen::ProMeshEdit`.
Topology-changing operations clear the element selection because indices move.

### Phase 06 — Shading / attribute tools

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-06-01 | Smooth / flat shading per face | Done | `SetSmoothShading`; panel tools; test |
| PM-06-02 | Smooth normal generation honouring hard edges | Done | `BuildRenderMesh` |
| PM-06-03 | Tangents + handedness for normal maps | Done | `BuildRenderMesh` |
| PM-06-04 | Vertex colour painting | Missing | Not started |

### Phase 07 — UV and materials

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-07-01 | Box-projection UVs with scale/rotation | Done | `BoxProjectUVs`; panel tool; test |
| PM-07-02 | Transform UVs on selection | Partial | `TransformUVs` exists; no panel tool |
| PM-07-03 | Material slots with per-face assignment | Done | `AssignMaterial`, panel Materials tab; test |
| PM-07-04 | Slot add/remove with face remap | Done | Panel + `ProMeshRemoveMaterialSlot` |
| PM-07-05 | Slot path editing via text field | Done | `ProMeshSetMaterialPath` |
| PM-07-06 | Material asset picker instead of text path | Missing | Inspector asset picker not wired to the panel |
| PM-07-07 | Per-section render grouping | Done | `BuildRenderMesh` section test |
| PM-07-08 | UV editor viewport / unwrap tools | Missing | Not started |

### Phase 08 — Rendering integration

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-08-01 | Derived render mesh uploaded to `SceneRenderer` | Done | `MaterialSceneBridge::Sync` |
| PM-08-02 | Dynamic update on revision change, release on delete/empty | Done | Bridge ProMesh entry lifecycle |
| PM-08-03 | Instances with material-slot sections, selection outline | Done | `BuildInstances` |
| PM-08-04 | Hidden actors respected | Done | `EditorHiddenComponent` check |
| PM-08-05 | Renders during Play-in-Editor | Done | Bridge syncs the active scene, which PIE swaps to the clone |
| PM-08-06 | Renders in the standalone runtime | Missing | Standalone runtime scene rendering is itself missing (roadmap B3) |
| PM-08-07 | Shadows / GI participation flags | Partial | Flags serialize and show in the Inspector. Shadow casting is a renderer-wide setting (`meshCastShadows`), so `castShadow` is not applied per actor for any mesh type; Lumenite GI emitters are collected only from `MeshRendererComponent`, so ProMesh actors do not contribute GI until converted (or the system is extended) |

### Phase 09 — Collision and navigation

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-09-01 | Collision generation from ProMesh geometry | Missing | Not started |
| PM-09-02 | Navigation contribution | Missing | Not started |
| PM-09-03 | Shipping path: convert to a static mesh asset | Done | `ProMeshConvertToStaticMesh` |

### Phase 10 — Asset conversion and scene integration

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-10-01 | Convert to `.lmesh` under `/Game/Meshes`, unique name | Done | `ProMeshConvertToStaticMesh` |
| PM-10-02 | Swap `ProMeshComponent` -> `MeshRendererComponent`, keep slot materials | Done | Same, undoable (restores the editable component) |
| PM-10-03 | Scene save/load of editable ProMesh actors | Done | Component `write`/`read`; `[scene]`/`[serialization]` pass |
| PM-10-04 | Convert an existing static mesh into an editable ProMesh | Missing | Import/triangulated conversion not started |
| PM-10-05 | Prefab / duplication support | Verify | Generic scene duplication copies the component; not exercised |

### Phase 11 — Editor workflow

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-11-01 | ProMesh as an editor mode, not a window | Done | Toolbar menu + Shift+3, `SetLevelMode` |
| PM-11-02 | Contextual panel far-left of the outliner, restored on exit | Done | `"promesh"` panel, `dockDir=Left` of `"outliner"`, `openByDefault=false` |
| PM-11-03 | Panel tabs Tools/Create/Details/Materials, tool parameters, stats | Done | `ProMeshPanel` |
| PM-11-04 | Panel requests are one-shot; EditorScreen owns mutation/undo | Done | `Consume*()` pattern |
| PM-11-05 | Actor gizmo and picking suppressed/replaced in ProMesh mode | Done | `Viewport`, `PanelContext` |
| PM-11-06 | Status/error reporting for rejected operations | Done | `LUMA_USER_WARN`/`ERROR` |
| PM-11-07 | Tool-specific viewport editing (drag extrude, edge slide, ...) | Missing | See PM-05-15 |

## Verification (current working tree)

- `cmake --build build --config Development --target LumaProMesh` — pass.
- `cmake --build build --config Development --target LumaScene` — pass.
- `cmake --build build --config Development --target LumaMaterialBridge` — pass.
- `cmake --build build --config Development --target LumaPanelProMesh` — pass.
- `cmake --build build --config Development --target LumaPanelViewport` — pass.
- `cmake --build build --config Development --target LumaEditor` — pass, `LumaEditor.exe` linked.
- `cmake --build build --config Development --target LumaTests` — pass.
- `LumaTests.exe [promesh]` — 18 cases / 314 assertions pass.
- `LumaTests.exe [scene],[serialization],[promesh]` — 121 cases / 1466 assertions pass
  (built-in component registry count updated for `ProMeshComponent`).
- Full `LumaTests.exe` suite — see roadmap change log for the recorded result.

Not verified: manual in-editor interaction (mode entry, picking, gizmo drag,
material editing, conversion) because the editor's UI cannot be driven by the
current automation flags. Do not claim those flows as tested until a manual or
scripted editor run is recorded.

## Known limitations (must not be advertised as done)

- No bevel, loop cut, bridge, boolean, mirror or array tools.
- Tool application is parameter-driven ("Apply"), not an interactive viewport
  preview with confirm/cancel (validation + undo are implemented).
- No marquee selection, no numeric transform entry, no local-orientation/pivot
  switching for geometry transforms.
- UV tooling is limited to box projection (plus an unwired transform helper).
- Material slots store virtual paths typed by hand; no asset picker yet.
- No collision/navigation generation from ProMesh geometry.
- `castShadow`/`affectGI` settings serialize but are not consumed by the
  ProMesh bridge entry.
- Static mesh -> ProMesh conversion is not implemented.
