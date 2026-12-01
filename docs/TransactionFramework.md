# Luma Editor — Unified Undo/Redo (Transaction) Framework

Developer guide for integrating editor operations with the one authoritative
editing history, `Luma::Editor::EditorHistory`
([Editor/LumaEditor/EditorHistory.h](../Editor/LumaEditor/EditorHistory.h)).

## Model

The history is **action-based**, not command-object based: a recorded entry is a
pair of closures — `undo` reverses an already-applied change, `redo` re-applies
it. Any subsystem records an edit by capturing whatever state it needs in those
two closures. State is captured **by value** (through the serialization /
reflection APIs), never by raw pointer, so an entry stays valid after the objects
it refers to are destroyed and recreated.

Each editing **document** (the open scene; in future, each open asset editor)
owns one `EditorHistory`. The scene's instance lives on `EditorScreen`
(`m_history`).

## Recording a single change

```cpp
// The change is applied first, then recorded (Push never calls redo()).
const std::string before = nameOf(e);
setName(e, "Rock");
history.Push("Rename 'Rock'",
    /*undo*/ [=] { if (valid(e)) setName(e, before); },
    /*redo*/ [=] { if (valid(e)) setName(e, "Rock"); });
```

Rules:
- Apply the change **before** `Push` (it records an already-applied edit).
- Guard scene access in both closures (`IsValid`) — the entity may have been
  destroyed and recreated by other history steps.
- Return early without pushing when nothing changed (**no-op**): a click that
  moves nothing, a drag back to the start, a rename to the same name.
- Do not push while `history.Applying()` is true (you are inside an undo/redo).

## Composite transactions (grouping)

Group several `Push` calls into one atomic entry:

```cpp
history.BeginTransaction("Delete 3 Objects");
for (Entity r : roots) deleteSubtreeUndoable(r);  // each calls Push
history.CommitTransaction();   // one entry; undo reverses all, redo reapplies all
```

- **Nesting**: transactions nest; only the outermost `CommitTransaction` records.
  A helper that opens its own transaction can be called inside a larger one.
- **No-op**: a transaction with no constituents records nothing.
- **Cancel / rollback**: `CancelTransaction()` runs the applied constituents'
  undos in reverse and records nothing — use it when a composite operation fails
  partway.
- Undo replays constituents in **reverse** order; redo in **forward** order.

## Continuous interactions (drags, scrubs)

One mouse drag = one undo entry. Capture the original state once at the start,
preview freely each frame, and record on release:

- Viewport gizmo drags: `EditorScreen::BeginTransformEdit` snapshots the affected
  transforms on drag start; `EndTransformEdit(committed)` records one entry on
  release, or discards on Escape/abort. Nothing is recorded if the net change is
  zero.
- Inspector numeric scrubs / focused fields / colour pickers:
  `BeginPropertyEditFrame` / `EndPropertyEditFrame` open a *session* that spans
  frames (tracked from `NumericResult::dragStarted/dragEnded`, text focus, and
  picker-open) and push **one** per-component diff when the session closes.

Always distinguish user edits from externally generated changes (animation,
simulation): only open a capture around an actual editing interaction, and never
during Play.

## Entity lifecycle (create / delete / duplicate / paste)

Use `ActorClipboard` ([Engine/Scene/include/Luma/Scene/ActorClipboard.h](../Engine/Scene/include/Luma/Scene/ActorClipboard.h))
to snapshot a subtree by value (components serialized, plugin/unknown payloads
preserved via `owners`, no entity pointers):

- **Create**: apply the creation, then `EditorScreen::RecordCreatedEntities(created, label)`
  — undo destroys the created subtree, redo pastes the snapshot back (same names
  and structure).
- **Delete**: snapshot each root with `ActorClipboard::Copy` *before*
  `DestroySubtree`, then push undo = paste under the original parent, redo =
  destroy the restored copy. A live-id handle (`shared_ptr<Entity>`) lets a later
  redo's new entity be removed by the next undo.
- **Duplicate / paste**: `RecordCreatedEntities`. Cut-paste is a move: snapshot
  the cut sources too and group source-removal + paste in one transaction.

Identifier policy: restored entities get **new** EnTT ids; internal
parent/child structure and names are preserved by the snapshot. Cross-subtree
entity references are not remapped (document if an operation needs that).

## Save-state tracking

- `MarkSaved()` on a successful save records the saved cursor.
- `IsModified()` is true whenever the cursor has moved from the saved point,
  **including** when the saved point was discarded by a new edit on another
  branch (`SavedStateReachable()` reports that case).
- Loading/replacing a document calls `Clear()` (resets to a clean baseline).
- Never infer "modified" from stack length alone.

## Capacity / memory

- `SetMaxDepth(n)` bounds committed entries; the oldest are evicted (cursor and
  saved marker shift with them). Default 128.
- Capture the minimum needed state (a property diff, a component payload, a
  subtree snapshot) — never serialize the whole scene for a small edit.

## UI integration

- Keyboard: `Ctrl+Z` undo, `Ctrl+Y` / `Ctrl+Shift+Z` redo, routed through
  `EditorScreen::PerformUndo/PerformRedo`. Suppressed while a text field is
  focused or a Material/Graph editor owns input.
- Edit menu: a dynamic section shows "Undo <description>" / "Redo <description>",
  disabled when unavailable. `UndoLabel()` / `RedoLabel()` / `Labels()` /
  `Cursor()` / `Count()` / `JumpTo(position)` back a History panel.

## Plugin safety

Do not retain callbacks or command objects owned by a plugin across its unload.
Capture plain data (serialized payloads, ids) in closures instead, so an entry
survives the plugin going away; on unload, clear history that references it.

## Future editors

Each asset editor that needs undo creates its own `EditorHistory` for its
document, uses the same `Push` / transaction contract above, activates its
history when its document is focused, and releases it on close. Scene replacement
or document closure must invalidate obsolete entries (call `Clear()`).
