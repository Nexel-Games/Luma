# ProMesh — Status & Design

Living status + design doc for the ProMesh modelling framework. Update the task
table and decisions as work lands.

## Current direction (decided 2026-12-06)

ProMesh becomes its **own dockable workspace window** in the editor's top window
strip (beside Home), built on the existing **AssetWindow** system (same as the
Material / XGraph / LumeX / RigBuilder editors). It is a full standalone
modelling workspace — "a 3D modelling app inside Luma" — not a side panel.

**Decisions:**
- **Full workspace.** The window hosts its own internal `DockSpace`: tool rail,
  viewport, World Outliner and Inspector (RigBuilderWindow is the template).
- **Replace the Home mode.** The `LevelMode::ProMesh` entry on the Home toolbar
  is replaced by an **"Open ProMesh"** action that opens the window. (Keep the
  `Shift+3` shortcut to open it.)
- **Mirrored viewport.** The window's viewport renders the *same active scene*
  through the *same editor camera* as Home (reusing `BuildDeferredSceneView` +
  the shared camera). It is not a separate scene or copy — ProMesh edits the
  live scene, so geometry appears identically in Home's viewport. When the
  ProMesh tab is the active docked window, Home isn't drawn (no double render).
- The **rail panel** already built (`Editor/panels/ProMesh`) is reused as the
  window's tool panel.

**Superseded:** the original "ProMesh is a mode, never a window/tab" line in the
feature spec. Latest direction wins.

## Architecture notes (verified)

- `AssetWindowManager` (`Editor/AssetWindows`) — `Open(AssetWindowDesc, workArea)`;
  desc has a `draw(ui, rect)` callback. Windows float, dock into the strip as
  tabs, maximize, close.
- `RigBuilderWindow` (`Editor/LumaEditor/RigBuilderWindow.*`) — template: owns a
  `std::unique_ptr<Slate::DockSpace>`, `AddPanel`/`DockWith` to lay out panels,
  its own `Gizmo`, a `Draw(ui, area)` that drives the dock.
- Editor camera + scene render live in `EditorScreen` (`BuildSceneView`,
  `BuildDeferredSceneView(w,h,...)`). The ProMesh window reuses these via
  callbacks supplied by EditorScreen (render-scene-to-texture, camera, scene,
  selection, gizmo) — mirroring RigBuilder's `characterInfo` callback pattern.

## Staged plan

**Stage 1 — Workspace shell.** `ProMeshWindow` class with internal dock: tool
rail + mirrored viewport + Outliner + Inspector. "Open ProMesh" action opens it;
remove `LevelMode::ProMesh`. Viewport mirrors the scene/camera. Deliverable: the
window opens in the strip, shows the live scene, rail is usable at full width.

**Stage 2 — Interaction parity.** Move ProMesh selection, geometry picking, the
transform gizmo and all tool application into the window's viewport (today they
live in EditorScreen's ProMesh-mode path). Create/edit/convert work from the
window.

**Stage 3 — Feature growth.** Additional modelling tools, more primitives,
snapping/overlays, UV & material workflows — per the ProMesh feature spec.

## Task log

| ID | Task | Status |
|----|------|--------|
| PW-01 | Rail panel rebuilt as Unreal-style category rail + metallic icon pack | Done (builds; reviewed in-editor) |
| PW-02 | ProMeshWindow shell (internal dock, open via strip) | Not started |
| PW-03 | Mirrored viewport (shared scene + camera) | Not started |
| PW-04 | Outliner + Inspector panels inside the window | Not started |
| PW-05 | Replace LevelMode::ProMesh with "Open ProMesh" | Not started |
| PW-06 | Move selection/picking/gizmo/tools into the window (Stage 2) | Not started |

## Icon pack

`Content/Editor/Luma_ProMesh/` (metallic, full-colour). 31 of 44 core roles
present; 25 still needed — see `ICON_PACK_MISSING.md`. Fallbacks in use meanwhile.
