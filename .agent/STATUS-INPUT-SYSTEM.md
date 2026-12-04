# STATUS — Task 011: Gameplay Input System

**Branch:** `agent/T-011-input-system` (off `agent/T-010-crxsh-physics` @ `d18ab3ff`)
**Spec:** `docs/Gameplay-Input-System/Input-System`
**Owner:** agent-led, milestone order A→F.
**Last updated:** 2026-12-01

---

## Goal

Asset-driven Gameplay Input System for Luma Engine: a native `.linput`
Input Action Asset containing multiple Action Maps → Actions → Bindings
(direct + composite), with Interactions, Processors, Control Schemes,
runtime Input Instances, an Input Mapping Editor, and exposure through the
Unified Engine API. Build on the existing GLFW/event platform foundation;
do not replace it. Preserve all protected systems (Landscape, CRXSH algos,
Material/Animation editors, etc.).

## Foundation found (existing engine)

- **Events:** `Luma::Event` + `Luma/Core/Events.h` (`KeyPressedEvent`,
  `MouseMovedEvent`, …). Keycodes are raw GLFW `i32`. No gamepad events yet.
- **Window/Platform:** `Luma::Window` (GLFW backend) — pointer lock, cursor,
  clipboard. `PollEvents()` drives the `EventCallback`.
- **Unified API:** `Luma::API` registry — `FunctionBuilder` / `ApiRegistry`,
  `ApiValue`/`ApiType` (Int carries enums/handles), `RegisterBuiltinApi`.
- **Asset:** `AssetTypeRegistry`, `AssetRegistry`, `AssetId` (128-bit).
- **Scene:** `ComponentRegistry` for native components.
- **Serialization:** `SerialValue` / `Json` / `Reflection`.
- **Tests:** Catch2 v3 via `Tests/CMakeLists.txt` → `LumaTests` (ctest).
- No pre-existing `Engine/Input` module; no GUID utility (Input carries its own).

## Milestones

| Milestone | Scope | State |
|-----------|-------|-------|
| A — Input Foundation | Device abstraction, control paths, control value types, input events, platform integration, device manager | **Complete** ✓ |
| B — Asset Architecture | `.linput` asset, Action Maps, Actions, Bindings, serialization, Asset Registry | **Complete** ✓ |
| C — Input Evaluation | Action phases, composites, interactions, processors, control schemes, conflict resolution | **Complete** ✓ |
| D — Runtime Input | Input instances, Input Component, device pairing, context switching, local players, rebinding | **Complete** ✓ |
| E — Editor | Input Mapping Editor (3-panel), control picker, Listen-for-Input, Input Debugger, undo/redo | Implemented; Development build and focused tests pass; parity gaps remain |
| F — Engine Integration | Project Settings, Play Mode, Unified API, CRXSH consumption, scripting contracts, tests | Not started |

## Milestone A — delivered

New module `Engine/Input` (`Luma::Input`, depends only on Core + Math):

- **Core** — `InputTypes` (DeviceType/ControlType, layout tokens), `InputValue`
  (POD tagged value Bool/Float/Vec2/Vec3, documented cross-type reads, analog
  precision preserved), `InputClock` (monotonic + ManualClock), `Guid`
  (128-bit stable id, UUIDv4 generate, string round-trip, deterministic
  FromKey).
- **Controls** — `ControlPath` parse/validate/round-trip for
  `<Device>/control`, wildcard `<*>`, unknown-but-valid layouts.
- **Devices** — `InputControl`, `InputDevice` base (immutable layout + current/
  previous state + change timestamps + reset-on-disconnect), `KeyCodes` +
  shared `KeyboardLayout` table, `KeyboardDevice`, `MouseDevice` (per-update
  delta/scroll reset; absolute position), `GamepadDevice` (sticks/triggers/
  buttons, honestly reports no haptics — no GLFW rumble backend), `VirtualDevice`
  (synthetic test input, DeviceType::Virtual), `DeviceManager` (ids, hot-plug
  connect/disconnect with state reset, enumeration, safe-token subscriptions).
- **Events** — `InputEvent` (timestamped, sequenced), `InputEventQueue`
  (bounded ring buffer, drop-oldest with `OverflowCount`/`PeakSize`
  diagnostics).
- **Platform** — `PlatformInputBridge` translates existing `Luma::Event`
  (`KeyPressed/Released`, mouse button/move/scroll, focus) into device state +
  queued events; derives mouse delta from absolute positions; releases held
  controls on focus loss; ignores key auto-repeat. Does **no** action routing,
  preserving editor/gameplay separation (spec §47).

Tests: `Tests/Input/` → standalone `LumaInputTests` target (links only
`Luma::Input`, fast). Covers control paths, value conversions, guids, device
state/edges, manager lifecycle, bounded queue overflow, and the platform bridge.

**Verification (2026-12-01):** configure OK; `LumaInputTests` builds clean
under `/W4 /WX`; **33 test cases / 2153 assertions pass** (ctest + direct run).
Hardware note: gamepad layout/state code is unit-tested via synthetic/virtual
devices only — no physical gamepad or GLFW joystick backend is wired yet, so
real-hardware gamepad input is **not** hardware-verified (spec §61).

## Milestone B — delivered

Authoring data model + serialization in `Luma::Input`, plus a new
`Luma::InputEngine` integration library (keeps runtime free of the Asset
module — spec §4):

- **Data model** (`Asset/DataModel.cpp`, headers under Actions/ ActionMaps/
  Bindings/ ControlSchemes/ Asset/): `InputActionAsset` → `ActionMap` →
  `InputAction` → `InputBinding` (Direct / Composite / CompositePart, flat with
  `parentId`) + `InputFeature` (interaction/processor descriptor: type + typed
  params) + `ControlScheme`. Every map/action/binding/scheme carries a stable
  `Guid`. Authoring operations (`AddMap`/`AddAction`) keep unique names and
  fresh ids. Value-type compatibility rules (spec §14) implemented.
- **Serialization** (`InputAssetSerializer`): versioned `.linput` JSON via
  `Luma::Serialization` (SerialValue/Json). Defensive loader — missing ids
  regenerated, duplicate ids de-duplicated, invalid control paths flagged but
  retained (no data loss), unknown enum strings defaulted, newer `formatVersion`
  best-effort, corrupted root rejected — all surfaced as `warnings` vs `error`.
  File load/save helpers.
- **Templates** (`InputAssetTemplates`): Empty / Basic Player / Vehicle / UI /
  Combined — ordinary editable assets, not hardcoded in the runtime (spec §43).
- **Asset Registry** (`Luma::InputEngine` / `InputAssetType`):
  `RegisterInputAssetType` registers the `.linput` type (id `input-actions`,
  name, icon, extension, optional open hook); `CreateInputAssetFile` writes a
  new template asset. NOTE: the returned `RegistrationToken` is RAII and must be
  held for the app lifetime — the Milestone F bootstrap will retain it.

Tests: `Tests/Input/AssetSerializationTests.cpp` (round-trip, stable ids, rename
preservation, multi-map, repair/validation, corruption) in `LumaInputTests`
(now **42 cases / 2198 assertions**); `Tests/Input/AssetTypeTests.cpp` in new
`LumaInputEngineTests` (**3 cases / 14 assertions** — type lookup, open hook,
file create+load).

**Verification (2026-12-01):** both test binaries build clean under `/W4 /WX`
and pass.

## Milestone C — delivered

Pure-runtime evaluation building blocks in `Luma::Input` (registries so custom
types register without touching core code — spec §17/§18/§19):

- **Processors** (`Processors/InputProcessor`): stateless `ProcessorFn` built
  from an `InputFeature`; ordered chains. Built-ins: Scale, Sensitivity, Invert,
  Clamp, Normalize, AxisDeadZone, StickDeadZone (radial), Exponent (response
  curve), Quantize, Swizzle. Unknown type → identity (never corrupts). Stateful
  Smoothing deferred to the runtime instance (spec §19) — Milestone D.
- **Composites** (`Composites/CompositeEvaluator`): 1DAxis, 2DVector (digital/
  normalized/analog modes), 3DVector, OneModifier, TwoModifiers. Diagonal
  normalization + opposing-control cancellation verified.
- **Interactions** (`Interactions/Interaction` + builtins): Press (press/
  release/both), Hold, Tap, SlowTap, MultiTap, Toggle (latched state), Repeat —
  all time-based (wall-clock `InputTime`, frame-rate independent), each driving
  the `ActionPhase` machine (Disabled/Waiting/Started/Performed/Canceled) with
  explicit started/performed/canceled edges.
- **Control schemes** (`ControlScheme`): `IsSatisfiedBy` + `SelectControlScheme`
  (most-specific satisfied scheme wins).
- **Conflict detection** (`Conflicts/ConflictDetector`): same-control bindings
  across different actions within one map + shared binding group; cross-map is
  not a conflict (spec §32); modifier-composite parts excluded; resolution left
  to the caller.

Durations stored as `InputTime` (f64) to avoid f32-widening errors at exact
timing boundaries. Tests: Processor/Composite/Interaction/Evaluation suites →
`LumaInputTests` now **73 cases / 2285 assertions**, clean `/W4 /WX`.

## Milestone D — delivered

Runtime input in `Luma::Input`, plus the Scene Input component in
`Luma::InputEngine`:

- **`InputInstance`** (`Runtime/InputInstance`): the keystone. Builds per-action
  runtime state and binding plans once; resolves control paths to live device
  controls (cached, re-resolved on device connect/disconnect and override
  change — spec §59). Each `Update(now)` runs the full pipeline (resolve → read
  device → binding processors → composite → action processors → arbitration →
  interactions/default behavior → phase → events). Independent per owner (two
  instances on one asset never cross — spec §22). Map enable/disable/switch;
  initial-state check so a held control doesn't fire a discrete action across a
  context switch (spec §23); full polling API (ReadBool/Float/Vec2/Vec3,
  IsPressed, Was{Pressed,Released,Performed}ThisUpdate, phase, duration,
  triggering device); action events with safe-token subscriptions.
- **Context stack** (`Runtime/InputContextStack`): push/pop/replace/clear;
  additive contexts union, an exclusive context blocks lower ones; deterministic
  (not iteration-order dependent — spec §24); `Apply` drives an instance's maps.
- **Device pairing + local players** (`Runtime/PlayerManager`): one independent
  instance per player slot paired to its own devices; join/leave notifications;
  no networking (spec §26).
- **Rebinding** (`Rebinding/RebindingOperation`): listens for the next newly
  actuated compatible control; excludes pointer motion and controls already held
  at start (so the mouse click that starts listening isn't captured — spec
  §40); device/control restrictions, excluded-control cancel, timeout.
- **Binding overrides** (`Rebinding/BindingOverrides` + instance): per-instance,
  keyed by stable binding Guid, never touching the asset (spec §16, §33); JSON
  save/load with validation (unknown bindings skipped).
- **Input component** (`Engine/InputComponent`, `Luma::InputEngine`): registered
  with the Scene ComponentRegistry via reflection; serializes asset ref + config
  (default map/scheme, auto-enable, player index, global maps, assignment mode).
  Owns no runtime state — the Milestone F play-mode system creates the instance.

NOTE: the stateful Smoothing processor (spec §19) is intentionally not yet
implemented (it needs per-instance filter state); it is not exposed in any UI,
so there is no disconnected control. It will be added with the play-mode update
in Milestone F if required.

Tests: `LumaInputTests` **90 cases / 2342 assertions** (runtime, context,
rebinding, overrides, players); `LumaInputEngineTests` **4 cases / 23
assertions** (asset type + Input component round-trip). Both clean `/W4 /WX`.

## Milestone E — implemented

New `Editor/InputEditor` module (`Luma::InputEditor`) integrated into the
existing editor:

- `.linput` open hook, Content Browser creation, default docking in the existing
  asset-window strip, live titles, save/dirty prompts, Save All, and global
  editor undo/redo history.
- Three-panel authoring UI for Action Maps, Actions & Bindings, and Properties;
  map/action CRUD, duplicate/reorder/search/default-map selection, action
  collapse, binding CRUD/reorder/copy/paste, 2D and OneModifier composites,
  device/group filtering, and map/action option menus.
- Properties for map, action, binding, composite, control scheme, interactions,
  and processors. Feature scalar parameters can be added, edited, and removed.
  Control selection uses the existing keyboard/mouse/gamepad layouts, filters
  for compatible controls, permits manual paths, and reports invalid or
  incompatible paths and detected binding conflicts.
- Listen-for-Input uses the existing rebinding operation with timeout,
  cancellation, Escape exclusion, device filters, and control compatibility.
  Live testing evaluates the selected map using `InputInstance`; the debugger
  shows connected device identifiers/layouts/control values, recent events,
  queue statistics, and live action value/phase/duration/triggering device.
- New `LumaInputEditorTests`: editor open, dirty-state, save/reload, and malformed
  asset error handling.

Verification (Development only): `LumaEditor`, `LumaInputTests`,
`LumaInputEngineTests`, and `LumaInputEditorTests` build; all three focused
Input test targets pass under CTest.

Remaining Milestone E parity work: per-binding context menus/keyboard shortcuts
and drag/drop reordering; default Control Scheme selection is not represented in
the current asset/runtime model; scheme device-combination validation and
per-requirement layout editing are limited; there is no hardware Gamepad
backend, and raw-versus-processed values/triggering binding are not exposed by
the current runtime debugger API. Do not treat these as implemented.

## Progress log

- **2026-12-01** — Read full Task 011 spec. Surveyed engine foundation
  (events, window, API registry, asset/component/serialization). Committed
  accumulated working-tree work as T-010 checkpoint `d18ab3ff`; created clean
  branch `agent/T-011-input-system`. Created this STATUS file.
- **2026-12-01** — **Milestone A complete.** Implemented `Engine/Input`
  foundation (16 source files), wired CMake into root build, added
  `Tests/Input` + `LumaInputTests`. Build clean, 33 cases / 2153 assertions
  pass.
- **2026-12-01** — **Milestone B complete.** Authoring data model +
  serialization + templates in `Luma::Input`; new `Luma::InputEngine` lib with
  `.linput` Asset Registry type. `LumaInputTests` → 42/2198;
  `LumaInputEngineTests` → 3/14. Both clean + green.
- **2026-12-01** — **Milestone C complete.** Processors, composites,
  interactions (time-based), action phase machine, control-scheme selection,
  conflict detection. `LumaInputTests` → 73/2285, clean + green.
- **2026-12-01** — **Milestone D complete.** `InputInstance`, context stack,
  `PlayerManager`, rebinding, binding overrides, Input component.
  `LumaInputTests` → 90/2342; `LumaInputEngineTests` → 4/23. Clean + green.
- **Milestone E implemented.** Added the Slate Input Mapping Editor, integrated
  `.linput` open/create/docking/save/undo flows, and added editor lifecycle
  tests. Verified with the Development editor build and focused Input tests;
  remaining spec-parity gaps are listed above.

## Next action

Milestone E — Editor: the Input Mapping Editor (Luma Slate) opened by
double-clicking a `.linput` asset — three-panel layout (Action Maps / Actions &
Bindings / Properties), control picker, Listen-for-Input, live action testing,
Input Debugger, document undo/redo. New `Luma::InputEditor` library depending on
Slate + Luma::Input + Luma::InputEngine. Study existing Slate editor windows
(e.g. Material/Rig) for conventions first.
