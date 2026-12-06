# Native NavMesh Baking Audit

Status: baseline audit for the geometry-based baking migration. This is an
implementation finding, not a claim that the current grid backend is a
production NavMesh.

## Current implementation

- `Engine/Navigation` owns a deterministic single-layer X/Z cell grid and A*
  queries. `NavigationWorld` belongs to `Scene`; generated data is transient.
- `BuildNavigation` collects enabled `NavMeshBoundsVolumeComponent` instances,
  merges their world AABBs, samples the first `LandscapeComponent` heightfield,
  and rejects sampled cells above the configured slope. Obstacle and excluding
  modifier volumes carve cells with agent-radius clearance.
- The backend has no polygon mesh, voxel heightfield, static-mesh triangle
  extraction, tile persistence, multiple vertical spans, or Recast/Detour
  integration. A bridge or a top floor cannot yet coexist over a lower floor.
- Navigation links, path queries, area cost, XGraph bindings, and editor
  Generate Navigation are already present and must remain stable during the
  backend migration.

## Screenshot diagnosis

The green striping was not terrain-collider evidence. The preview emitted an
independent flat quad at every cell centre height. On a slope, neighboring
quads therefore had incompatible edges and their two triangles met in visibly
stepped stripes. The preview has been changed to derive shared corners from
adjacent samples and apply a rendering-only 0.03 m offset. This fixes the
display artifact but does not turn the cell grid into polygon navigation data.

## Agent grounding finding

`PathFollowingSystem` currently writes intent into the scene-only
`CharacterControllerComponent`, which directly changes the transform on X/Z.
It does not route navigation movement through
`PhysicsCharacterControllerComponent`. The CRXSH kinematic controller itself
uses a centre-origin capsule and correctly targets `ground.y + height / 2`
when grounded, but the current landscape is not registered as a CRXSH
heightfield/triangle collider. Consequently, terrain penetration or floating
cannot be corrected by a NavMesh draw offset or path projection alone.

## Migration order

1. Keep the current public `NavigationService` API as the Luma-native facade.
2. Add unified world-space source-triangle extraction, beginning with
   Landscape heightfield triangles and existing physics colliders.
3. Add a real landscape collision provider shared by physics and baking.
4. Evaluate and integrate a pinned Recast/Detour release behind the facade;
   preserve its license notice and keep its types out of scene/gameplay APIs.
5. Replace the grid result with tiled, multi-layer polygon/detail-mesh data;
   use its detail mesh for debug rendering and serialize validated tiles.
6. Route navigation path following into CRXSH movement intent and use feet
   positions for navigation projection. Physics remains responsible for floor
   contact, steps, gravity, and penetration recovery.

## Immediate validation

- Baked overlay: continuous shared-edge terrain surface with blocked cells
  omitted; it is rendering-only and depth-tested.
- Remaining blockers before a production claim: no static geometry extraction,
  no terrain physics collider, no multi-layer data, no tile persistence, and
  path following still bypasses CRXSH.
