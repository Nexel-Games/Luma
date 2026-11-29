# Canvas Component

`Luma::CanvasComponent` is the serialized scene configuration that hosts a Canvas Asset. It is
registered through the standard component registry and may be attached to any scene entity. The
built-in `Canvas` entity template creates an entity with this component under the
`User Interface` actor category.

## Serialized properties

| Property | Type / default | Contract |
|---|---|---|
| `asset` | string / empty | Virtual `.lcanvas` path. Empty represents an unsaved authoring document. |
| `renderMode` | `ScreenSpaceOverlay` | Overlay, camera, or world-space target. |
| `scaleMode` | `ScaleWithScreenSize` | Pixel, screen-relative, or physical scale policy. |
| `lifetime` | `Scene` | Scene, owner, or explicitly persistent ownership. |
| `inputPolicy` | `Receive` | Pass through, receive, or block gameplay input. |
| `targetCamera` | string / empty | Stable scene-reference boundary resolved by the later runtime service. |
| `sortOrder` | `0` | Canvas ordering within the target. |
| `instantiateOnStart` | `true` | Create a runtime instance during UI scene initialization. |
| `visibleOnStart` | `true` | Initial instance visibility. |
| `updateWhilePaused` | `false` | Whether runtime updates continue while gameplay is paused. |
| `pixelsPerUnit` | `100` | World-space conversion, constrained to a positive Inspector range. |

Live instance handles are deliberately absent. Phase 03 owns them in the runtime scene service so
scene serialization never persists stale process-local handles.
