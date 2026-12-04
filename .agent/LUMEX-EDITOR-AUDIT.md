# LumeX Editor — Phase 01 Foundation Audit

Date: 2026-12-04
Scope: what exists in the engine/editor that the LumeX particle editor must reuse, what the
runtime already guarantees, and the concrete gaps the editor has to close.

## 1. Runtime (Engine/LumeX)

Already present and usable:

- `LumeXSystemAsset` / `LumeXEmitterAsset` (`Assets/LumeXAssets.h`) with JSON
  `Serialize()` / `Deserialize()` and 11 built-in templates (`MakeTemplate`).
- `LumeXService` (`Runtime/LumeXService.h`): instance lifecycle (activate / pause / reset),
  fractional spawning, bursts, 12 shapes, gravity/wind/drag/curl/vortex, plane collision,
  parameter storage, event queue, pooling, statistics, `CollectRenderSprites`.
  It is CPU-authoritative and deterministic given a seed.
- `LumeXSceneSystem`: play-mode and editor-authoring stepping plus
  `CollectActiveSceneSprites`, already registered by `EditorScreen`.
- Components, actor templates, reflection, XGraph nodes, project settings, unified API.

Gaps that matter to the editor:

- User parameters are copied into the instance but never sampled during simulation, so they
  are currently inert. The editor's Parameters panel must be backed by real bindings.
- No lifetime curves/gradients: color is a linear start→end lerp, size is constant per
  particle. A curve editor needs runtime sampling.
- No multi-renderer list, no module list, no graph/nodes, no timeline checkpoints in the
  asset model. These are authoring-model additions.

## 2. Editor shell

Already present and reusable:

- `AssetWindowManager` (`Editor/AssetWindows`) provides native asset-editor tabs with
  float/dock/minimize, drag, title, `requestClose`, `onClosed`; asset editors are created
  per asset id (e.g. `material:/Game/...`).
- `Slate::DockSpace` provides the whole dock tree, tab drag-docking, splitter layout,
  `SaveLayout` / `ApplyLayout`, `SetCloseHandler`, reset layout support.
- `Slate::Context` provides every control the editor needs: `SpinBox`, `Slider`, `Toggle`,
  `Combo`, `Checkbox`, `TreeNode`, `CollapsingHeader`, `Selectable`, `PropertyRow`,
  `SearchBox`, `VerticalScroll`, `OpenMenuBelow`, `BeginModal`, `SplitterV/H`,
  `PanelWithTitle`, plus a raw `DrawList` for the graph/preview/timeline canvases.
- `EditorScreen` already routes `AssetType::LumeX` (`openLumeX`) to `OpenLumeXEditor`, and
  creates `.lumex` files from `CreateLumeXAsset`.

Gap: `EditorScreen::OpenLumeXEditor` is a stub — it only browses the Content Browser and
sets `m_inspectAsset`. There is no `LumeXEditor` class, no tab, no document, no panels.

## 3. Asset / menu / settings integration

- `AssetType::LumeX` is registered with extensions `lumex`, `lmuex`, a native extension,
  a thumbnail renderer, and an open handler. Creating and double-clicking work.
- The LumeX menu, module catalog, parameter definitions, timeline/curve state, and
  performance/debug panels do not exist yet.
- Project Settings for LumeX (`LumeXProjectSettings::Global`) and Editor Preferences surfaces
  exist for other systems; LumeX-specific preferences are not exposed in the editor.

## 4. Integration points chosen

- New module `Editor/LumeXEditor` (mirrors `Editor/MaterialEditors`), linked by `LumaEditor`.
- One `LumeXEditor` instance per open `.lumex` asset, each hosted in its own
  `AssetWindowManager` window id (`lumex:<path>`), so state is independent and docking /
  persistence work through the existing shell.
- The editor owns a real `LumeXService` preview instance; scrubbing, play/pause/step/reset,
  curves, parameters and module toggles all drive that instance, and the preview panel draws
  the runtime's actual `RenderParticleSprite` output.
- The document (emitters, modules, graph, parameters, curves, playback) serializes into the
  same `.lumex` JSON through new additive keys so older assets still load and newer assets
  round-trip. Undo/redo uses document JSON snapshots.
- "Compile" maps graph/module authoring into the runtime emitter config and validates it,
  producing real diagnostics that gate play.

## 5. Deliberately out of scope for this task

- GPU simulation, fluid simulation, advanced multi-renderer GPU paths. The editor targets the
  existing CPU-authoritative runtime and states where a feature is CPU-only.
- Networked/remote preview.

## 6. Verification plan

- Build `LumaEditor` (`Ninja Multi-Config`, Development).
- Extend `Tests/LumeX/LumeXTests.cpp` for curves, parameter bindings, and editor document
  round-trip/compile where it can be tested headlessly.
- Run `LumaTests.exe "[lumex]"` and confirm no regressions in the existing LumeX suite.
