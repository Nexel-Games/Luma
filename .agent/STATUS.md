# Luma UI Framework checkpoint

Active task: implement the full native Luma UI Framework from the approved roadmap.

Completed:
- Phase 00 investigation and integration report in `Documentation/Frameworks/UI/Architecture.md`.
- Phase 01 runtime module under `Engine/UI/Runtime`.
- Persistent element IDs, instance/generation handles, hierarchy registry, and element type registry.
- CMake and focused tests integrated.
- Phase 02 versioned `.lcanvas` serialization and validation with unknown-field preservation.
- Atomic Canvas Asset file replacement and failed-load document preservation.
- Native Canvas asset type, serialized Canvas Component, and `User Interface > Canvas` template.
- Phase 03 Canvas Instance and Canvas Service with shared immutable assets and isolated live state.
- Generation-checked instance handles plus scene, owner, persistent, and transient cleanup paths.
- Phase 04 responsive layout engine with safe areas, reference scaling, cached invalidation,
  overlay/free anchors, horizontal/vertical flex, grid, wrap, and size/aspect constraints.
- Phase 05 renderer-independent Canvas geometry, ordering, opacity, rotation, nested clipping,
  texture resolution, progress fills, compatible batching, metrics, and native Renderer submission.
- Phase 06 cached UTF-8 text layout, alignment/wrapping/fallback, production runtime font atlas
  ownership, glyph rendering, sprite UVs, rectangles/ellipses, images, and directional progress.
- Phase 07 foundation in the separate `Editor/CanvasEditor` module: validated document state,
  hierarchy/library/details/neutral-preview workspace, save, dirty tracking, undo/redo, subtree
  deletion, cycle-safe reparenting, first-save assignment service, reopen, and Content Browser
  asset-window integration.

Last verification (2026-11-28):
- Configure: `Scripts/_env.bat cmake --preset msvc` — passed.
- Build: `Scripts/_env.bat cmake --build build --config Development --target LumaTests -j 4` — passed.
- Tests: `build/bin/Development/LumaTests.exe "[ui][layout]" --reporter compact` — 80 assertions in 6 test cases passed.
- Tests: `build/bin/Development/LumaTests.exe "[ui]" --reporter compact` — 642 assertions in 25 test cases passed.
- Tests: `build/bin/Development/LumaTests.exe "[ui][render]" --reporter compact` — 46 assertions in 7 test cases passed.
- Tests: `build/bin/Development/LumaTests.exe "[ui]" --reporter compact` — 693 assertions in 32 test cases passed.
- Tests: `build/bin/Development/LumaTests.exe "[rendering][vulkan][ui]" --reporter compact` — 451 assertions in 1 test case passed with no validation errors.
- Tests: `build/bin/Development/LumaTests.exe "[ui][typography]" --reporter compact` — 39 assertions in 6 test cases passed.
- Tests: `build/bin/Development/LumaTests.exe "[ui]" --reporter compact` — 739 assertions in 38 test cases passed.
- Tests: `build/bin/Development/LumaTests.exe "[rendering][vulkan][ui]" --reporter compact` — 456 assertions in 2 test cases passed, including real font atlas upload/teardown with no validation errors.
- Tests: `build/bin/Development/LumaTests.exe "[scene][templates]" --reporter compact` — 52 assertions in 7 test cases passed.
- Build: `Scripts/_env.bat cmake --build build --config Development --target LumaTests` — passed.
- Tests: `build/bin/Development/LumaTests.exe "[ui][canvas-editor]"` — 22 assertions in 4 test cases passed.
- Tests: `build/bin/Development/LumaTests.exe "[ui]"` — 766 assertions in 43 test cases passed.
- `LumaCanvasEditor` compiled. The `LumaEditor` target remains blocked by an unrelated existing
  `MaterialPreview::RenderCharacter` call/signature mismatch in `EditorScreen.cpp:1657`.
- Vulkan emitted environment layer warnings; no UI test failed.

Preservation note: the checkout already contains extensive unrelated uncommitted animation,
asset-import, renderer, Slate, and editor work. Do not overwrite or revert it. Canvas work currently
touches only root/test CMake files plus new `Engine/UI/Runtime`, `Tests/UI`, and UI documentation.

Phase 07 now includes the docked authoring workspace, actor creation and assignment, live primary
and selected camera modes, spatial editing, visual anchor presets, Slate color controls, bindings,
and an animation timeline. In a temporary TestProject copy, verified actor asset creation,
assignment, text save, camera composition, drag/undo, and hiding the camera. Development focused
checks passed for UI/Slate drawing/Outliner (861 assertions in 60 cases) and Content Browser
(82 assertions in 10 cases; thumbnail thread coverage excluded).

Latest Debug build and content staging completed. The rebuilt editor reopened an existing Canvas
from the Content Browser, applied a centered anchor without moving the text, set an RGBA color,
authored two timeline keys, and saved those fields to the asset. The focused Debug check passed
487 assertions in 68 cases. The final Inspector arrangement is in Debug because the running
Ancient Ruines Development editor held the Canvas Editor DLL.

Next action: continue with the gameplay API, input routing, and runtime playback integration in
the roadmap. World-space display is now present in the editor viewport; runtime/game-view
composition and world-space pointer hit testing remain separate follow-up work.

Canvas Editor polish: type-specific spawn sizes, contextual Details with numeric controls under
Advanced Properties, searchable texture and font pickers with previews, and a searchable Canvas
actor slot. The Development build completed and focused tests passed (994 assertions in 76 cases).
Verified in a temporary project that Image, Panel, and Text spawn at the expected sizes, and
texture and font selections appear on the design surface and serialize when saved.

World-space Canvas viewport bridge (2026-11-29): scene Canvas actors in World Space now resolve
their `.lcanvas`, project it through the actor transform using Pixels Per Unit, render below
viewport chrome/gizmos, and hot-reload saved assets. Debug `LumaEditor` and `LumaTests` built;
`[slate][draw],[ui]` passed 854 assertions in 59 cases. An isolated Ancient Ruines smoke project
visually confirmed the projected canvas in the main viewport while the real project remained open.
