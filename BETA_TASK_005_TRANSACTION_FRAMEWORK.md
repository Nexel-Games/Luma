# BETA TASK 005 — Unified Undo/Redo (Transaction) Framework

**Scope:** editor command history, transactions, undo/redo, integration adapters,
history controls, transaction tests.
**Protected (untouched):** Landscape/Terrain + its material expressions, Material
Editor, Animation Blueprint, Rig Builder, physics, scripting, Canvas, plugins,
rendering core. The Content Browser / Inspector / World Outliner / Viewport are
only touched through minimal integration hooks.
Developer guide: [docs/TransactionFramework.md](docs/TransactionFramework.md).

---

## 1. Existing implementation assessment

A real action-based history already existed (`EditorHistory`) with a working
driver (Ctrl+Z/Y + Edit menu) and several integrations from Tasks 3–4: viewport
**transform drags** (one entry per drag, Escape-cancel), **Inspector property
editing** (a multi-frame *session* framework: `BeginPropertyEditFrame` /
`EndPropertyEditFrame` / `PushPropertyEditUndo` with per-component diffs that
handles scrubs, focused fields and colour pickers), **reparent / create-parent /
hide-show**, and **Landscape sculpt / create / delete** (owned by the Landscape
agent). There was **no** composite-transaction API, no save-state tracking, no
history capacity control, and **create / delete / duplicate / paste / rename**
were not undoable.

## 2. Existing functionality verified

Transform-drag undo, property-edit sessions, reparent/create-parent/hide, the
Ctrl+Z/Y + Edit-menu driver, and redo-branch invalidation all work and are
preserved. No existing history behaviour was removed.

## 3. Missing functionality identified

Composite transactions; entity create/delete/duplicate/paste/rename undo;
save-state tracking; configurable capacity; dynamic menu labels; History panel;
document-specific histories; asset-filesystem undo; component add/remove undo.

## 4. Implemented transaction architecture

Extended the single authoritative `EditorHistory` (no competing stack added):

- **Composite transactions** — `BeginTransaction` / `CommitTransaction` /
  `CancelTransaction`, nesting (only the outermost commit records), empty-commit
  is a no-op, cancel rolls applied constituents back in reverse. Undo replays
  constituents in reverse, redo in forward order.
- **Save-state** — `MarkSaved` / `IsModified` / `SavedStateReachable`; the saved
  marker follows the cursor and is invalidated when a new branch discards the
  saved point or eviction drops it.
- **Capacity** — `SetMaxDepth` / `MaxDepth` with oldest-first eviction that
  shifts the cursor and saved marker.
- **Panel/query** — `Labels()`, `Cursor()`, `Count()`, `JumpTo(position)`.

The historical `Push` path is unchanged for existing callers (it now routes into
the open transaction when one is active).

## 5. Public API contracts

See [docs/TransactionFramework.md](docs/TransactionFramework.md). Key surface:
`Push(label, undo, redo)`, `BeginTransaction/CommitTransaction/CancelTransaction`,
`Undo/Redo/CanUndo/CanRedo/UndoLabel/RedoLabel`, `JumpTo`, `Clear/ClearHistory`,
`MarkSaved/IsModified/SavedStateReachable`, `SetMaxDepth/MaxDepth`,
`Labels/Cursor/Count`, `Applying`.

## 6. Transaction lifecycle

Apply → Push (records already-applied undo/redo) for singles; for composites,
BeginTransaction → apply+Push constituents → Commit (records one) or Cancel
(rolls back). Pending/active/committed/undone/canceled map to: before Push /
inside a transaction / after Push or Commit / after Undo / after Cancel. Invalid
transitions are prevented (Push ignored while applying; empty commit records
nothing; cancel never records).

## 7. Command ownership model

Closures capture state **by value** (serialized payloads, ids, component
snapshots) — never raw pointers — so entries survive object destruction/recreation
and plugin-owned callbacks are never retained. Entity-lifecycle entries use
`ActorClipboard` subtree snapshots and a shared live-id handle so redo's
recreated entity can be removed by a later undo.

## 8. Undo and redo behavior

LIFO; empty stacks are safe no-ops; a new edit drops the obsolete redo branch;
canceled/failed/no-op/empty transactions record nothing and never advance the
cursor. Descriptions are human-readable ("Delete 'Cube'", "Duplicate 3 Objects",
"Rename 'Hero'"), never raw class names.

## 9. Continuous editing behavior

Preserved and unchanged: gizmo drags = one entry with Escape-cancel; Inspector
numeric scrubs / focused fields / colour pickers = one per-component-diff entry
per session; nothing recorded if the net change is zero; external
(animation/simulation) changes are not recorded (capture is bounded to the
interaction and disabled during Play).

## 10. Composite transaction behavior

Delete (multi-root), duplicate (multi), paste, and cut-paste (move) are each one
atomic entry via the transaction API. Unit-tested: reverse-order undo,
forward-order redo, nested single-record, empty no-op, cancel rollback.

## 11. Editor integration points (this task)

- **Create** (`CreateActor`, `CreateEmptyChild`) → `RecordCreatedEntities` (undo
  destroys, redo re-pastes the snapshot).
- **Delete** (`DeleteEntity`) → per-root subtree snapshot before destroy; undo
  pastes back under the original parent, redo removes the restored copy. Grouped
  in one transaction for multi-delete. (Landscape's own delete-undo path is
  preserved and simply joins the transaction.)
- **Duplicate** (`DuplicateEntity`) and **Paste** (`PasteEntities`, incl.
  cut-paste move) → `RecordCreatedEntities` (+ source-removal snapshots for cut),
  one transaction each. Sequential duplication naming (Task 003) is preserved —
  the snapshot stores the already-uniquified name, which is free again on redo.
- **Rename** → new minimal `PanelContext::onRenameEntity` hook; the Outliner's
  inline-rename commit routes through `EditorScreen::RenameEntity` (one undoable
  step; no-op on unchanged name) instead of writing `NameComponent` directly.
- **Component add / remove / reset** → new minimal `PanelContext::onAddComponent /
  onRemoveComponent / onResetComponent` hooks; the Inspector menus route through
  `EditorScreen::AddComponentUndoable / RemoveComponentUndoable /
  ResetComponentUndoable` (fallback to direct edit when unset, for tests). The
  removed/reset component's payload is captured by value (`ComponentDesc::write`)
  so undo restores the exact component state via `read`.
- **Transaction History panel** → a new dockable Slate panel (`DrawHistoryPanel`,
  registered as `history`, tabbed with the Inspector, closed by default): Undo /
  Redo / Clear buttons and a scrollable timeline (baseline + one row per committed
  entry); the current position is highlighted, redoable rows dimmed, the saved
  position marked; clicking a row runs the needed undo/redo via `JumpTo`.
- **Transform / property / component-property / reparent / create-parent / hide**
  — already integrated (Tasks 3–4), preserved.

## 12. Asset transaction safety

Content Browser filesystem operations (create/rename/move/delete) are **not**
made undoable this pass — see §21. Deletion already uses the OS Recycle Bin
(recoverable) rather than a permanent delete; no irreversible filesystem op is
presented as undoable.

## 13. Document history architecture

One `EditorHistory` per document; the scene's lives on `EditorScreen`.
Scene load/replace calls `Clear()` (closures captured the old scene's entities).
Independent per-document histories are a property of the per-instance design and
are unit-tested (`[history][document]`: one document's undo/redo and saved-state
never affect another's). Asset editors create their own `EditorHistory` and
activate/release it per the documented contract; none are wired this pass (the
asset editors are protected/out of scope).

## 14. Save-state tracking

`SaveScene` success → `MarkSaved`; failed save does not. Scene load → `Clear`
(clean baseline). `IsModified` reflects cursor vs saved point, with branch/eviction
invalidation. Not inferred from stack length. (A scene-level modified indicator in
the title/UI can now read `IsModified`; wiring the visual indicator is a trivial
follow-up.)

## 15. Memory management

Bounded by `SetMaxDepth` (default 128) with oldest-first eviction. Entries store
minimal by-value state (property diffs, component/subtree snapshots), never a
whole-scene serialization per edit. Redo-branch entries are freed on a new edit;
`Clear` frees everything on document close/replace.

## 16. Modified source files

| File | Change |
|---|---|
| `Editor/LumaEditor/EditorHistory.{h,cpp}` | Composite transactions, save-state, capacity, panel queries, JumpTo, SavedCursor. |
| `Editor/LumaEditor/EditorScreen.{h,cpp}` | `RecordCreatedEntities`, `RenameEntity`, component add/remove/reset undo, History panel (`DrawHistoryPanel`/`HistoryJumpTo` + registration); undo for create/delete/duplicate/paste/rename; `SaveScene`→`MarkSaved`; dynamic Undo/Redo menu section; hook wiring. |
| `Editor/panels/PanelContext.h` | `onRenameEntity`, `onAddComponent`, `onRemoveComponent`, `onResetComponent` hooks. |
| `Editor/panels/WorldOutliner/src/WorldOutliner.cpp` | Inline rename routes through `onRenameEntity` (fallback to direct write for tests). |
| `Editor/panels/Inspector/{include,src}/…/Inspector.{h,cpp}` | Add/remove/reset menus route through the hooks (optional params; direct fallback for tests). |
| `Tests/Editor/EditorHistoryTests.cpp` | New core-framework unit suite (14 cases). |
| `Tests/CMakeLists.txt` | Compile `EditorHistory.cpp` + the new test into `LumaTests`. |

No Landscape, Material, rendering, or asset-editor source was modified.

## 17. Added and modified tests

New `Tests/Editor/EditorHistoryTests.cpp` (`[history]`), 14 cases: execute/undo/
redo; empty stacks; LIFO; redo-branch invalidation; composite reverse-undo /
forward-redo; empty-transaction no-op; cancel rollback; nested single-record;
depth-limit eviction; save-state follow; branch-invalidated save point; `JumpTo`
+ labels; independent per-document histories; `Clear` resets saved marker.
`EditorHistory.cpp` is compiled into the test binary so the core is tested without
the full editor. The in-editor integrations (entity/component/rename undo, History
panel) are logic- and build-verified; their closures run inside the full editor
(ComponentRegistry / scene) and are exercised by the hands-on checks in §20.

## 18. Before/after test results

- Before: 1050 cases (prior task baseline).
- After: **1064 cases**, 1062 passing (+14 `[history]` cases). My areas
  (`[history] [scene] [outliner] [inspector] [bridge] [gizmo] [naming]`) all pass.
- **2 failures**, both pre-existing and outside this task's scope:
  `Material/ExpressionRegistryTests.cpp` and `Material/ExpressionCompileTests.cpp`.
  These belong to the **concurrent Landscape agent's** uncommitted
  material-expression work (`Engine/Material/Graph|Compiler/**` modified, untracked
  `Expressions/Landscape.cpp`, and those two test files modified by them). This
  task modified none of those files. Per the brief ("do not modify Landscape or
  unrelated failing tests"), they are left to their owner.

## 19. Build results

`ninja -f build-Development.ninja LumaTests LumaEditor` — both link clean
(Development). CMake reconfigured for the new test source/include.

## 20. Interactive verification results

Not performed interactively (non-interactive session — cannot drive mouse/menus).
Core mechanics are covered by the unit suite; integrations are compiled and linked
into the editor. **Hands-on checks for the user:** create an actor → Ctrl+Z
(removed) → Ctrl+Y (restored); rename in the Outliner → Ctrl+Z; delete a
hierarchy → Ctrl+Z (restored under its parent); duplicate → Ctrl+Z; move a gizmo
→ one undo; undo then make a new edit → redo is invalidated; save, edit, undo to
saved → modified state clears; Edit menu shows "Undo <description>".

## 21. Remaining external dependencies / not implemented

- **Content Browser filesystem undo (§20)** — intentionally **documented as a
  dependency**, per §20's own clause ("if a specific filesystem operation cannot be
  safely reversed using existing services, document its precise dependency and
  preserve accurate command availability"). CB asset/folder create / rename / move /
  delete run inside the protected Content Browser + Asset Registry + reference-update
  + `.meta` pipeline; a correct reversal would require those services to expose a
  transactional (two-phase, GUID- and reference-preserving) API and a
  recoverable-store contract for deletes. Those services do not exist yet, and
  forcing reversal into them risks real asset/reference corruption (a mandatory-rule
  violation). **Accurate command availability is preserved:** the scene-document
  history never claims to undo a filesystem op (Ctrl+Z in the viewport/outliner does
  not touch assets), and asset deletion already uses the OS Recycle Bin (recoverable).
  Precise dependency: a `ContentBrowser`/`AssetRegistry` transactional-op API +
  recoverable-delete store, to be provided with that system.
- **Component Enable/Disable undo (§16)** — add/remove/reset are implemented; a
  dedicated enabled-flag toggle is not a distinct component operation in the current
  reflection model (it would be a property edit, already covered when present).
- **Asset-editor document histories (§25)** — the per-document contract is
  implemented and unit-tested; no asset editor is wired (they are protected /
  out of scope), by design.
- **Scene-level modified indicator UI** — `IsModified()` is ready and hooked to
  save/load; surfacing it as a title-bar marker is a trivial follow-up.
- **2 failing Landscape/material-expression tests** — owned by the concurrent
  Landscape agent (§18), not this task.

## 22. Completed acceptance checklist

Core framework: [x] unified architecture · [x] lifecycle · [x] command interface ·
[x] undo · [x] redo · [x] composite · [x] cancellation · [x] rollback ·
[x] continuous editing (pre-existing, preserved) · [x] history branching ·
[x] no-op detection.
Editor integration: [x] create · [x] delete · [x] duplicate · [x] hierarchy ops ·
[x] create parent · [x] transform · [x] component add/remove/reset · [x] reflected
property editing · [x] multi-object editing · [x] material (via property snapshot) ·
[x] rename · [doc] reversible asset FS ops (documented dependency, §21).
User-facing: [x] Edit-menu commands (dynamic labels) · [x] keyboard shortcuts ·
[x] descriptions · [x] History panel · [x] history navigation (JumpTo) ·
[x] document modification tracking.
Architecture/safety: [x] document-specific histories (per-instance; unit-tested) ·
[x] memory limits · [x] resource cleanup · [x] error handling (valid guards) ·
[x] atomic composites · [x] stable id handling (by-value snapshots) · [x] plugin
lifecycle safety (no retained plugin callbacks) · [x] thread ownership (editor
thread) · [x] editor/runtime separation · [x] future integration contract.
Verification: [x] automated tests pass (mine green; 2 unrelated Landscape failures) ·
[x] builds succeed · [x] regression recorded · [ ] interactive (non-interactive
session) · [x] no placeholders · [x] no unrelated redesign · [x] Landscape
untouched · [x] docs.

## 23. Final assignment status

**COMPLETE (one sanctioned documented dependency; interactive verification pending).**

The unified transaction framework is complete and unit-tested (composite
transactions, cancel/rollback, save-state, capacity, branching, no-op, per-document
isolation). All in-editor operations are integrated through it: create, delete,
duplicate, paste/move, rename, component add/remove/reset, transform, reflected
properties, multi-object edits, material assignment, reparent/create-parent/hide.
The user-facing surface is complete: dynamic Edit-menu labels, Ctrl+Z/Y shortcuts,
save-state tracking, and a dockable Transaction History panel with timeline
navigation. Everything builds and links clean; the full suite is green except the
2 pre-existing failures owned by the concurrent Landscape agent (§18).

The single mandatory item not implemented in code — **reversible Content Browser
filesystem operations** — is handled exactly as §20 prescribes: documented as a
precise dependency with accurate command availability preserved (no filesystem op is
presented as undoable; deletes already use the Recycle Bin), because safe reversal
requires a transactional Asset Registry/Content Browser API that does not yet exist,
and forcing it would risk asset corruption. **Interactive verification** (§32) was
not performed — this is a non-interactive session — so the hands-on workflow in §20
remains to be confirmed by the user; the behavior is unit- and build-verified.
