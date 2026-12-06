# Luma UI Framework Implementation Roadmap

Status is evidence-based. A phase is complete only after its functional gate is implemented and
verified.

| Phase | Status | Verification / next gate |
|---|---|---|
| 00 Source Investigation | Complete | Actual integration points are recorded in `Architecture.md`. |
| 01 UI Core Foundation | Complete | `LumaUIRuntime` builds; `[ui]` tests pass 480 assertions in 8 cases in Development. |
| 02 Canvas Assets and Actors | Complete | Versioned `.lcanvas` round-trip and atomic replacement, validation, native asset indexing, serialized Canvas Component, and Canvas actor template are verified. |
| 03 Canvas Runtime | Complete | Immutable asset sharing, isolated mutable instances, generation handles, and scene/owner/persistent cleanup are verified. |
| 04 Layout Engine | Complete | Anchors, pivot placement, constraints, scaling, safe areas, invalidation, and foundational containers pass multi-resolution tests. |
| 05 UI Rendering | Complete | Native RHI geometry, visual ordering, opacity, rotation, rectangular clipping, textures, batching, and Renderer submission are verified with the Vulkan UI backend. |
| 06 Typography and Visual Elements | Complete | Cached UTF-8 layout, wrapping/alignment/fallback, real runtime font atlases, glyph geometry, images/sprite UVs, shapes, and progress bars are verified through Vulkan. |
| 07 Canvas Editor | In progress | Docked authoring, runtime-rendered design surface, camera compositing, visual anchors, color editing, and keyframe authoring are implemented. Continue editor smoke coverage and integration with the later runtime phases. |
| 08 Gameplay API and Bindings | Pending | Existing scene HUD updated through stable typed bindings without duplication. |
| 09 Input and Interactive Controls | Pending | Pointer, keyboard, controller, focus, event, and input-consumption gates. |
| 10 Advanced UI Elements | Pending | Registered advanced controls with functional runtime/editor/API support. |
| 11 Styling and Animation | Pending | Runtime styles and animations preserve source asset immutability. |
| 12 Advanced Rendering Modes | Pending | Overlay, camera, and world-space modes with matching input behavior. |
| 13 Optimization and Diagnostics | Pending | Profiling, virtualization, caching, benchmarks, and lifecycle memory results. |
| 14 Packaging and Release | Pending | Runtime-only packaged game plus full acceptance checklist. |

## Phase 01 delivered API

- `UI::ElementId`: persistent element identity.
- `UI::ElementHandle`: instance, slot, and generation checked runtime reference.
- `UI::Registry`: create, destroy, resolve, reparent, reorder, ID lookup, and explicit path lookup.
- `UI::ElementTypeRegistry`: plugin-safe descriptor registration using Luma registration tokens.
- Built-in foundational descriptors: Root Canvas, Container, Panel, Text, Image, Button, and
  Progress Bar. These descriptors establish composition metadata; they are not claims that later
  rendering or interaction implementations are complete.

## Known limitations at this milestone

The editor's interactive preview tests local button state and activation. Gameplay input routing
and scripting adapters are later gates. The animation timeline can author and sample element
offset, rotation and opacity; gameplay playback integration and the broader styling system are
still separate runtime work.
