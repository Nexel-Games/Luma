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
| PM-02-06 | Place new primitive at the cursor/view surface | Done | `ProMeshPlaceDrop` (landscape/ground raycast, accept/cancel overlay) |
| PM-02-07 | Parametric primitives: kind+params retained, editable, regenerate | Partial | See below |

#### Parametric primitives (procedural edit) — 2026-12-07

`ProMeshComponent` now stores `parametric` + `primitiveKind` + `primitiveParams`
(serialized in `ComponentRegistry.cpp`, round-trip tested). A placed primitive
stays parametric; the ProMesh panel's **Create** category shows per-kind shape
properties (`ProMeshPanel::DrawParametricProps`) that regenerate the mesh live
via `EditorScreen::RegenerateParametricProMesh` (one undo step, non-committing).
The first destructive edit through `ProMeshEdit` **commits** the primitive to a
free-form mesh (clears `parametric`, captured in undo). Stairs is procedural:
`autoStepCount` derives `steps` from run/`tread` via
`ProMesh::ApplyPrimitiveDerivations` (`[promesh]` "Stairs auto step count...").

Done: infrastructure, serialization, per-kind property UI (all kinds, shown in
every category), commit-on-first-edit, Stairs auto-step. **Procedural resize**:
scaling a parametric primitive in Object mode with the Scale gizmo drives its
dimensions via `ProMesh::ScalePrimitiveParams` and regenerates live (e.g. a longer
staircase gains steps); one non-committing undo step (`ProMeshBeginGizmo`/
`ProMeshGizmoDrag`/`ProMeshEndGizmo`, `m_proMeshParamResize`). Tests:
`[promesh]` "Scaling a parametric staircase...".
**Stairs styles** (advanced generator): `PrimitiveParams::stairStyle` selects
0 = Closed (steps filled solid to the ground — the solid-base look, default) or
1 = Open (floating tread slabs with open risers; `thickness` is the tread slab
thickness). Chosen via a segmented control in `DrawParametricProps`; serialized
and round-trip tested. Tests: `[promesh]` "Open-style stairs float their
treads..." (closed touches Y=0, open floats a rise less its thickness; equal
face counts).
**Window mullions + sill** (advanced generator): `PrimitiveParams::mullionsX`
/`mullionsY` add evenly-spaced vertical/horizontal glazing bars dividing the
opening, and `sillDepth` projects the sill ledge outward (+Z) across the full
width (0 = flush). Panel fields Vertical Bars / Horizontal Bars / Sill
Projection; serialized + round-trip tested. Tests: `[promesh]` "Window mullions
add bars and a projecting sill..." (bar count → box count, sill projection
extends max Z).
**Doorway header** (advanced generator): `PrimitiveParams::headerHeight` sets the
lintel beam height explicitly (0 = auto, legacy 80%-opening behaviour). Panel
field "Header Height"; serialized + round-trip tested. Test: `[promesh]`
"Doorway header height controls the lintel beam".

**Arch watertight fix**: `BuildArch` no longer extrudes a concave annular
profile with a single n-gon cap (which triangulated badly and left the inner
curve open / see-through). It now emits the solid as per-segment quads — outer
wall, inner wall, front/back strips and two end caps — so every edge is shared
by exactly two faces. Test: `[promesh]` "Arch is a watertight solid with no open
inner curve" checks zero boundary edges across 60/180/270/340° ranges.
**Arch legs + orientation**: the arch sweep is now centred on the apex (a true
∩ with level feet) instead of a sideways band. `PrimitiveParams::legHeight`
adds straight vertical posts under each foot down to Y=0, lifting the band by the
leg length (0 = bare band). Panel field "Leg Height"; serialized + round-trip
tested. Test: `[promesh]` "Arch legs raise the band onto posts..." (feet stay on
the ground; total height grows by exactly the leg length).
**Cone/Cylinder height segments**: both lathe primitives now honour `segments`
(default 1) by inserting intermediate rings along the axis; Cone exposes a new
"Height Segments" field (Cylinder already had one). Test: `[promesh]` "Cylinder
and cone honour height segments".

**Auto mesh collider (convex hull) — 2026-12-07**: ProMesh primitives now
auto-get a collider that tracks geometry. New CRXSH kernel shape
`Collision::ConvexShape` (hull points + GJK/EPA narrowphase vs
Sphere/Box/Capsule/Convex, plus convex-vs-Plane and convex-vs-Heightfield vertex
tests; AABB-approx raycast + inertia). New engine `MeshColliderComponent`
(registered, reflected, Inspector via default reflection drawer); at play begin
`PhysicsSceneSystem::BuildCollider` builds the hull from the entity's live
`ProMeshComponent.mesh.positions` (entity scale baked, ≤256 verts used directly
else a 26-dir k-DOP reduction), so edits/extrusions update collision with no
sync. `EditorScreen::ProMeshPlaceDrop` emplaces a `MeshColliderComponent` on every
placed primitive. Tests: `[crxsh][convex]` kernel (cube rests on floor, raycast),
`[crxsh][integration][meshcollider]` (ProMesh box drops and rests). Variant
`ShapeData` append is backward-compatible (existing physics suites green).
**Sphere hemisphere + Torus arc**: Sphere reuses `angularRange` as a polar sweep
(180 = full, 90 = hemisphere; a flat cap seals any partial sweep). Torus reuses
`angularRange` as the major sweep (360 = full loop, less = a capped arc / curved
tube); default set to 360. Panel: "Arc" deg fields. Tests: `[promesh]` "Sphere
polar sweep makes a sealed hemisphere" and "Torus arc sweeps part of the ring and
caps its ends" (both watertight — 0 boundary edges). This completes the approved
advanced-generator list.
**Compound decomposition — 2026-12-07**: `BuildMeshColliderShape`
(`PhysicsSceneSystem.cpp`) splits the mesh into connected components (union-find
over vertices joined through shared faces) and builds one `ConvexShape` per
component, assembled into a kernel `CompoundShape` when there is more than one
(single component → a lone hull). Disjoint pieces — open stair treads, window
mullion bars, door jambs, arch legs — now collide as their own solids with the
gaps between them left open, instead of one merged hull that fills the gaps. A
mesh with no face connectivity falls back to a single all-vertex hull. Tests:
`[crxsh][integration][meshcollider]` "a two-piece mesh collider keeps its gap
open" (a ball dropped down the gap between two separate boxes falls through to the
floor rather than resting on a merged hull) plus the existing single-box drop.
Partial/Missing: dedicated bounding-box dimension handles (resize currently via
the Scale gizmo); convex collider raycast is AABB-approximate; a single concave
component still collides as its convex hull (decomposition is per connected
component, not convex decomposition of one shell). Not yet visually verified in a
running editor.

### Phase 03 — Selection

| ID | Item | Status | Evidence / notes |
|---|---|---|---|
| PM-03-01 | Object / Vertex / Edge / Face selection modes | Done | `SelectionMode`, panel palette |
| PM-03-02 | Selection conversions (faces<->vertices<->edges) | Done | `Operations`; conversion test |
| PM-03-03 | Grow / shrink selection (vertex, edge, face) | Done | `GrowVertices`/`ShrinkVertices` + `GrowFaces`/`ShrinkFaces`/`GrowEdges`/`ShrinkEdges`; selection-strip Grow/Shrink buttons + viewport right-click menu; `[promesh]` grow/shrink tests |
| PM-03-04 | Viewport picking (ray hit face, nearest vertex/edge on hit face) | Done | `RaycastMesh`; pick path in `EditorScreen::ProMeshPick` |
| PM-03-05 | Additive (Shift) and toggle pick | Done | Viewport routes `additive`; `ProMeshPick` |
| PM-03-06 | Select All / Clear Selection | Done | Panel buttons |
| PM-03-07 | Marquee / rectangle drag selection | Done | Viewport left-drag box-select in ProMesh mode (`ProMeshBoxSelect` projects verts/edge-mids/face-centres to NDC; Shift adds, Ctrl removes, Alt still orbits). Rectangle overlay drawn during the drag |
| PM-03-09 | Region select: Linked / Inner / face loop along axis | Done | `SelectLinkedFaces`, `SelectInnerFaces`, `SelectFaceLoop` (X/Y/Z); selection-strip Linked/Inner buttons + viewport right-click context menu (`BuildProMeshSelectMenu`); `[promesh]` linked/inner/loop tests |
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
| PM-05-05 | Extrude edges | Done | `ExtrudeEdges`; the Model **Extrude** tool extrudes edges when the selection mode is Edge (faces otherwise) |
| PM-05-06 | Weld / merge by distance | Done | `MergeByDistance`; test |
| PM-05-07 | Subdivide (per-face) | Done | `Subdivide`; test |
| PM-05-08 | Triangulate | Done | `Triangulate` |
| PM-05-09 | Fill holes | Done | `FillHoles` |
| PM-05-10 | Flip / recalculate normals | Done | `FlipNormals`, `RecalculateNormals` |
| PM-05-11 | Mesh cleanup operation | Done | `CleanupMesh`; degenerate-face test |
| PM-05-12 | Bevel edges | Done | `BevelEdges` (chamfer strips + corner caps, watertight on a closed manifold); Model-category **Bevel** tool (Amount), Edge/Face/Vertex/Object selection. Tests: `[promesh]` "Bevel turns every cube edge into a watertight chamfer" (26 faces / 24 verts, 0 boundary edges), single-edge watertight, amount validation. Single-segment (flat) chamfer only — no rounded multi-segment profile yet |
| PM-05-13 | Loop cut / edge loops | Done | `InsertEdgeLoop` (N evenly-spaced loops across the quad ring, or one sliddable loop); Model **Loop Cut** tool, Edge mode. Tests: `[promesh]` loop-cut row/multi/cube-watertight/reject |
| PM-05-14 | Bridge, chamfer, boolean, mirror, array modifiers | Done | `BridgeFaces` (Model **Bridge**, two faces), `BevelEdges` chamfer (done earlier), `BooleanMesh` union/difference/intersect (Model **Boolean**, BSP CSG against a second selected ProMesh actor baked into local space), `MirrorMesh` (Mesh **Mirror**), `ArrayMesh` (Mesh **Array**), plus `SolidifyMesh` shell (Mesh **Solidify**). Tests: `[promesh]` mirror/array/solidify/bridge/boolean(union,difference,intersect,reject). Boolean output is geometrically closed but may carry T-junctions (BSP property; renders fine, not combinatorially manifold) |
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
| PM-07-02 | Transform UVs on selection | Done | `TransformUVs`; UVs **Transform UV** tool (Offset U/V, Scale, Rotation) |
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
| PM-09-01 | Collision generation from ProMesh geometry | Partial | Auto convex-hull `MeshColliderComponent`, decomposed into a compound of per-connected-component hulls at play begin (see Phase 02 collider notes). No per-shell convex decomposition of a single concave component yet |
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
- `LumaTests.exe [promesh]` — 51 cases / 595 assertions pass (loop cut, mirror,
  array, solidify, bridge, boolean union/difference/intersect added).
- Full `LumaTests.exe` suite — 1312 cases / 72522 assertions pass (no regressions).
- `cmake --build build --config Development --target LumaTests LumaEditor` — pass;
  `LumaTests.exe` and `LumaEditor.exe` both linked.

Not verified: manual in-editor interaction (mode entry, picking, gizmo drag,
material editing, conversion) because the editor's UI cannot be driven by the
current automation flags. Do not claim those flows as tested until a manual or
scripted editor run is recorded.

## Known limitations (must not be advertised as done)

- Loop cut, edge extrude, bridge, mirror, array, solidify and boolean
  (union/difference/intersect) are implemented and unit-tested. Boolean uses a
  BSP CSG and produces geometrically-closed solids that may carry T-junctions
  (not combinatorially manifold); no convex decomposition of a single concave
  shell. Boolean operates between the active actor and one other selected
  ProMesh actor.
- Modelling tools (except interactive face Extrude) apply via "Apply" with
  numeric parameters, not an interactive viewport drag preview (validation +
  undo are implemented).
- No numeric transform entry, no local-orientation/pivot switching for geometry
  transforms. (Marquee box-select and region/loop selection are implemented.)
- UV tooling: box projection and a transform tool (offset/scale/rotate); no UV
  unwrap editor.
- Material slots store virtual paths typed by hand; no asset picker yet.
- No collision/navigation generation from ProMesh geometry.
- `castShadow`/`affectGI` settings serialize but are not consumed by the
  ProMesh bridge entry.
- Static mesh -> ProMesh conversion is not implemented.
