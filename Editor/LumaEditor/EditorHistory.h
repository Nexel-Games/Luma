#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Luma/Core/Types.h"

namespace Luma::Editor {

// Unified editor undo / redo framework (one authoritative history per editing
// document, e.g. the open scene).
//
// Each entry is a reversible change expressed as two actions: `undo` reverses it
// and `redo` re-applies it. `Push` records a change that has ALREADY happened,
// so it does not call `redo`; it also drops any redoable entries ahead of the
// cursor (the usual "new edit clears the redo branch" behaviour).
//
// Composite transactions (`BeginTransaction` / `CommitTransaction` /
// `CancelTransaction`) group several `Push` calls into ONE undoable entry whose
// undo reverses the constituents in reverse order and whose redo re-applies them
// in forward order. Transactions nest: only the outermost commit records. A
// cancel rolls the applied constituents back and records nothing.
//
// While `Undo()` / `Redo()` (or a cancel rollback) run an action, `Applying()`
// is true so the code that performs the reversal can avoid recording it as a
// brand-new history entry.
//
// Save-state: `MarkSaved()` remembers the current cursor as the on-disk state;
// `IsModified()` is true whenever the cursor has moved away from it (including
// when the saved point was discarded by a new edit on a different branch).
//
// The stack is intentionally action-based (not command-object based) so any
// subsystem can record an edit by capturing whatever state it needs in the two
// closures. Asset references and entity payloads are captured by value (via the
// serialization/reflection APIs) rather than by raw pointer, so an entry stays
// valid after the objects it refers to are destroyed and recreated.
class EditorHistory {
public:
    using Action = std::function<void()>;

    // Record an already-applied change. `label` names it for the Edit menu
    // ("Translate 3 Objects", "Delete Cube"). Ignored while an undo/redo is
    // applying. Inside an open transaction the change is accumulated into the
    // transaction instead of recorded immediately.
    void Push(std::string label, Action undo, Action redo);

    // --- Composite transactions ------------------------------------------
    // Open a transaction; subsequent Push() calls accumulate into it until the
    // matching CommitTransaction(). Transactions nest (only the outermost one
    // records). The label is taken from the outermost Begin (a Push label is
    // used as a fallback when the Begin label is empty).
    void BeginTransaction(std::string label);
    // Close the current transaction. At the outermost level this records one
    // entry for the accumulated changes, or nothing when none were made (no-op).
    void CommitTransaction();
    // Abandon the current transaction, rolling its already-applied constituents
    // back in reverse order. Records nothing. At nested levels it only unwinds a
    // level; the constituents roll back when the outermost cancel runs.
    void CancelTransaction();
    bool InTransaction() const { return m_txnDepth > 0; }

    bool CanUndo() const { return m_cursor > 0; }
    bool CanRedo() const { return m_cursor < m_entries.size(); }
    // "" when nothing is available; otherwise the label of the next entry.
    const std::string& UndoLabel() const;
    const std::string& RedoLabel() const;
    // All committed entry labels, oldest first (for the History panel).
    const std::vector<std::string>& Labels() const { return m_labelCache; }
    // Entries [0, Cursor) are applied; [Cursor, Count) are redoable.
    usize Cursor() const { return m_cursor; }
    usize Count() const { return m_entries.size(); }

    void Undo();
    void Redo();
    // Undo or redo until the cursor reaches `position` (0..Count), running each
    // step in order. Used by the History panel to jump to a point.
    void JumpTo(usize position);
    void Clear();
    void ClearHistory() { Clear(); }

    bool Applying() const { return m_applying; }

    // --- Save-state ------------------------------------------------------
    void MarkSaved() { m_savedCursor = static_cast<isize>(m_cursor); }
    bool IsModified() const { return static_cast<isize>(m_cursor) != m_savedCursor; }
    bool SavedStateReachable() const { return m_savedCursor >= 0; }
    // Cursor position of the last MarkSaved (-1 when unreachable). For the panel's
    // saved-state marker.
    isize SavedCursor() const { return m_savedCursor; }

    // --- Capacity --------------------------------------------------------
    // Maximum committed entries kept; the oldest are evicted past this. At least
    // one entry is always allowed. Shrinking evicts immediately.
    void SetMaxDepth(usize depth);
    usize MaxDepth() const { return m_maxDepth; }

private:
    struct Entry {
        std::string label;
        Action undo;
        Action redo;
    };

    // The real recording path (the historical Push body): drops the redo branch,
    // appends one entry, evicts past the depth limit, and keeps the saved cursor
    // consistent through both.
    void RecordEntry(std::string label, Action undo, Action redo);
    void RebuildLabelCache();

    std::vector<Entry> m_entries;
    usize m_cursor = 0;          // entries [0, m_cursor) are applied; [m_cursor, end) are redoable
    usize m_maxDepth = 128;      // oldest entries drop past this
    bool m_applying = false;
    isize m_savedCursor = 0;     // cursor at the last MarkSaved; -1 = unreachable (edited away)

    // Open-transaction accumulation (constituents are already applied by the
    // caller, like Push; we store their undo/redo to compose one entry).
    usize m_txnDepth = 0;
    std::string m_txnLabel;
    std::vector<Action> m_txnUndo;  // in application order
    std::vector<Action> m_txnRedo;

    std::vector<std::string> m_labelCache;  // mirrors m_entries labels (panel)
};

}  // namespace Luma::Editor
