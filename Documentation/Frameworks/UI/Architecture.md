# Luma UI Framework Architecture

## Integration report

This report records the Phase 00 source investigation against the current Luma Engine checkout.
The product specification's class and directory names are design input; the paths below are the
actual integration surface.

| Concern | Existing integration point | UI decision |
|---|---|---|
| ECS and actors | `Engine/Scene/Scene`, EnTT registry, `EntityTemplateRegistry` | Canvas Actor is an entity template that adds a serialized Canvas Component. UI elements remain in an independent registry. |
| Components and reflection | `ComponentRegistry`, `ComponentReflection`, `SerialValue` | Register Canvas Component through the existing component registry and reflected serialization. Transient instance handles are not serialized. |
| Scene persistence | `SceneSerializer` and registered component serializers | Canvas configuration round-trips with scenes; `.lcanvas` asset contents use their own versioned serializer. |
| Asset indexing | `AssetType`, `AssetRegistry`, `AssetScanner`, metadata GUIDs | Add a Canvas asset type and `.lcanvas` mapping; use stable asset metadata rather than file paths as runtime identity. |
| Content Browser | `Editor/panels/ContentBrowser` and `AssetWindows` | Add Canvas creation/open actions and a Canvas asset editor descriptor. |
| Actor creation | `EntityTemplateRegistry`, consumed by World Outliner | Register Canvas under the `User Interface` category; no new actor inheritance hierarchy. |
| Inspector | reflected component properties plus panel-specific drawers | Expose applicable Canvas configuration through the existing inspector registry; mode-specific properties are conditional. |
| Window management | `EditorScreen`, `DockSpace`, editor asset-window descriptors | Canvas Editor is a dedicated editor workspace/document with its own dock layout, not a Slate overlay over the scene viewport. |
| Rendering | `UIDrawData`/`UIDrawCommand`, Vulkan UI pass, deferred renderer submission | Runtime UI produces renderer-facing draw data without depending on Slate. Overlay integration reuses the established backend contract. |
| Camera preview | editor scene render targets and external UI textures | Canvas Editor preview consumes the selected camera's render target; it must not capture editor gizmos. This remains a Phase 07 integration. |
| Input | core application events and editor Slate input | Runtime UI receives normalized input through a dedicated router. Slate remains editor-only. |
| Registration/plugins | `RegistrationToken` and `RegistrationSet` | Element types use the same RAII registration lifetime pattern. Live-use unload protection is added with runtime instances. |
| Play lifecycle | `SceneRunner` play-scene clone and scene systems | Canvas instances attach to play-scene ownership and are destroyed on owner teardown unless explicitly persistent. |
| C++/Lua/XGraph | native scene/runtime APIs exist; complete Lua and XGraph UI surfaces do not | Implement one native UI service first. Language adapters call it; they do not create separate runtimes. Missing adapters are explicit later-phase dependencies. |
| Build/package | modular CMake targets and runtime/editor separation | `Luma::UIRuntime` is a standalone engine module. `CanvasEditor` will be a separate editor target absent from packaged runtime linkage. |

## Core identities and ownership

`ElementId` is the persistent 128-bit identity stored in a Canvas Asset. `ElementHandle` contains
the Canvas Instance identity, slot, and generation. A handle therefore cannot resolve against a
different instance, and slot reuse cannot revive a stale handle.

Each Canvas Instance owns one `UI::Registry`. The registry owns lightweight elements, their
parent-child order, and component data. The root cannot be destroyed or reparented. Reparenting
rejects cycles. Duplicate names are legal, but path lookup returns `AmbiguousPath` rather than
choosing arbitrarily.

## Coordinate convention

The authoritative layout representation is `RectTransform`: normalized parent-relative anchors,
pixel offsets, normalized pivot, scale, and clockwise-positive rotation in framebuffer coordinates.
The runtime uses a top-left origin with +X right and +Y down, matching the renderer's UI output.
Layout code will derive final rectangles from these values rather than storing a competing position
and size representation.

## Current dependency boundaries

- Runtime UI may depend on Core, Math, Serialization, Asset, and renderer-facing RHI contracts.
- Runtime UI must not depend on Slate, LumaEditor, or CanvasEditor.
- CanvasEditor may depend on Runtime UI and Slate.
- Typography shaping, Lua exposure, XGraph nodes, controller navigation, world-space hit testing,
  and packaged-game validation are not currently complete engine services. Their adapters will be
  introduced at the roadmap phases that exercise them, with limitations documented rather than
  replaced by disconnected systems.
