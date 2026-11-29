# Canvas Runtime

`CanvasService` owns live `CanvasInstance` objects. Each instance holds a shared, immutable
`CanvasAsset` resource and a private mutable `UI::Registry` built from that asset.

## Instance creation

```cpp
CanvasService ui;
auto result = ui.Instantiate(asset, {
    .ownership = CanvasOwnership::Scene,
    .scene = sceneIdentity,
    .visible = true,
});
if (!result) {
    // result.error contains a stable UI diagnostic and context.
}
```

Creation validates the complete source asset before allocating a service slot. It then creates the
root, resolves parents independently of file order, copies authoring defaults into live elements,
and applies serialized sibling order. Failed creation leaves the service unchanged.

## Handle validity

`CanvasInstanceHandle` contains service identity, slot, and generation. It cannot resolve through a
different service, and destroying/reusing a slot increments its generation. `ElementHandle`
independently contains the owning Canvas Instance registry identity, slot, and generation. An
element handle from a destroyed or different Canvas Instance therefore cannot resolve.

Call `CanvasService::Resolve()` when entering an operation; do not retain raw `CanvasInstance*` or
`Element*` pointers across destruction, scene transition, or instance rebuild.

## Ownership

- `Scene`: `DestroyForScene(sceneIdentity)` removes instances belonging to that scene.
- `Owner`: `DestroyForOwner(ownerIdentity)` removes instances explicitly scoped to an owner.
- `Persistent`: scene/owner and transient cleanup do not remove the instance; its explicit owner
  must eventually call `Destroy`.
- `DestroyTransient()` removes every non-persistent instance during broad runtime shutdown.

Destruction releases the complete mutable element registry immediately. Rendering, input, event,
and resource subscriptions added by later phases must be owned by `CanvasInstance` so this same
destruction path remains the single cleanup boundary.
