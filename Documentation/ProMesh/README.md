# ProMesh

ProMesh is Luma's native editable polygon-mesh modelling subsystem. Its
authoritative data is an indexed polygon mesh with n-gon faces, per-corner UVs,
material slots and smooth-shading flags. Triangle render data is derived from
that editable representation.

**Status: Partial / editor vertical slice.** The engine mesh model, primitive
generators, selection operations, topology operations, scene component and
render bridge exist. The public-beta roadmap does not consider ProMesh a
complete modelling package; some operations are not exposed or verified
end-to-end, and standalone rendering is not established.

## Current workflow

1. Open a scene and enter the ProMesh editing workflow available in the current
   editor build. Earlier builds expose it as the ProMesh editor mode; the
   workspace/window transition is tracked separately in
   [ProMesh status](../../docs/ProMesh/STATUS-PROMESH.md).
2. Create a ProMesh object from one of the procedural primitives or attach/edit
   a `ProMeshComponent`.
3. Select Object, Vertex, Edge or Face mode. Use viewport picking to select
   geometry; supported selection conversion and grow/shrink operations work on
   connected topology.
4. Apply available transforms and mesh operations. The supported core includes
   extrude, inset, duplicate, delete, weld/merge-by-distance, subdivide,
   triangulate, fill holes, normal operations, cleanup, box UV projection,
   smooth/flat shading and material-slot assignment.
5. Save the scene. The editable mesh is serialized with scene component data.
6. Convert the ProMesh object to a static `.lmesh` mesh when a renderable
   static-mesh asset is needed. This conversion is undoable.

Available procedural shapes include box, plane, cylinder, sphere, cone, torus,
capsule, prism, stairs, ramp, arch, doorway, window, wall, slab and custom
polygon. Dimensions are in metres. Most primitives are based on X/Z with the
base at Y=0; spheres and capsules are centered.

## Editing model

- Faces store corner vertex indices and optional per-corner UVs. Materials are
  stored as virtual asset paths in mesh slots.
- Adjacency is derived from polygon connectivity. Rebuild adjacency after
  topology changes; indices into a previous adjacency are stale after mutation.
- Mesh operations mutate the editable mesh. The editor snapshots mutations for
  undo; engine-level operation availability alone does not guarantee that an
  operation is wired to the current editor panel.
- Viewport geometry and selection overlays are editor feedback, not collision
  or navigation geometry.

## Not complete or not verified

The public-beta roadmap marks ProMesh partial. Bevel, loop cut, bridge, boolean
and modifier workflows; marquee selection; numeric transform entry;
interactive previews; material asset picking; a UV editor; collision/navigation
generation; static-mesh-to-ProMesh conversion; GI participation; and standalone
rendering are missing or not verified as supported end-to-end workflows.
Low-level engine operation functions and editor tool labels exist for some of
these areas, but they do not establish that the corresponding editor task is
usable and reliable. Do not treat a toolbar entry or native API as proof that
the feature works end-to-end.

For the staged implementation plan and workspace state, see
[ProMesh status](../../docs/ProMesh/STATUS-PROMESH.md) and
[ProMesh beta scope](../../docs/ReleaseAudit/PUBLIC_BETA_ROADMAP.md).

