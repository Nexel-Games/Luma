#include "EditorHistory.h"

#include <utility>

namespace Luma::Editor {

void EditorHistory::Push(std::string label, Action undo, Action redo) {
    if (m_applying || !undo || !redo) return;
    if (m_txnDepth > 0) {
        // Accumulate into the open transaction; the constituent is already
        // applied by the caller (like a plain Push).
        if (m_txnLabel.empty()) m_txnLabel = label;
        m_txnUndo.push_back(std::move(undo));
        m_txnRedo.push_back(std::move(redo));
        return;
    }
    RecordEntry(std::move(label), std::move(undo), std::move(redo));
}

void EditorHistory::RecordEntry(std::string label, Action undo, Action redo) {
    // A new edit abandons any redo branch ahead of the cursor. If the saved
    // state lived in that branch, it is no longer reachable.
    if (m_cursor < m_entries.size()) {
        if (m_savedCursor > static_cast<isize>(m_cursor)) m_savedCursor = -1;
        m_entries.erase(m_entries.begin() + static_cast<isize>(m_cursor), m_entries.end());
    }
    m_entries.push_back({std::move(label), std::move(undo), std::move(redo)});
    // Bound memory: drop the oldest entries past the depth limit, shifting the
    // cursor and the saved marker with them.
    if (m_entries.size() > m_maxDepth) {
        const usize drop = m_entries.size() - m_maxDepth;
        m_entries.erase(m_entries.begin(), m_entries.begin() + static_cast<isize>(drop));
        if (m_savedCursor >= 0) {
            m_savedCursor -= static_cast<isize>(drop);
            if (m_savedCursor < 0) m_savedCursor = -1;  // saved entry fell off the end
        }
    }
    m_cursor = m_entries.size();
    RebuildLabelCache();
}

void EditorHistory::BeginTransaction(std::string label) {
    if (m_applying) return;
    if (m_txnDepth == 0) {
        m_txnLabel = std::move(label);
        m_txnUndo.clear();
        m_txnRedo.clear();
    } else if (m_txnLabel.empty()) {
        m_txnLabel = std::move(label);
    }
    ++m_txnDepth;
}

void EditorHistory::CommitTransaction() {
    if (m_txnDepth == 0) return;
    if (--m_txnDepth > 0) return;  // inner commit: wait for the outermost
    if (m_txnUndo.empty()) {       // no constituents: a no-op, record nothing
        m_txnLabel.clear();
        return;
    }
    std::vector<Action> undos = std::move(m_txnUndo);
    std::vector<Action> redos = std::move(m_txnRedo);
    m_txnUndo.clear();
    m_txnRedo.clear();
    std::string label = std::move(m_txnLabel);
    m_txnLabel.clear();
    RecordEntry(
        std::move(label),
        [undos] {
            for (auto it = undos.rbegin(); it != undos.rend(); ++it) (*it)();
        },
        [redos] {
            for (const auto& redo : redos) redo();
        });
}

void EditorHistory::CancelTransaction() {
    if (m_txnDepth == 0) return;
    if (--m_txnDepth > 0) return;  // inner cancel: unwind one level only
    // Roll the already-applied constituents back in reverse order. Guard with
    // `m_applying` so the rollback does not record new entries.
    if (!m_txnUndo.empty()) {
        m_applying = true;
        for (auto it = m_txnUndo.rbegin(); it != m_txnUndo.rend(); ++it) (*it)();
        m_applying = false;
    }
    m_txnUndo.clear();
    m_txnRedo.clear();
    m_txnLabel.clear();
}

const std::string& EditorHistory::UndoLabel() const {
    static const std::string kEmpty;
    return CanUndo() ? m_entries[m_cursor - 1].label : kEmpty;
}

const std::string& EditorHistory::RedoLabel() const {
    static const std::string kEmpty;
    return CanRedo() ? m_entries[m_cursor].label : kEmpty;
}

void EditorHistory::Undo() {
    if (!CanUndo() || m_applying) return;
    m_applying = true;
    m_entries[--m_cursor].undo();
    m_applying = false;
}

void EditorHistory::Redo() {
    if (!CanRedo() || m_applying) return;
    m_applying = true;
    m_entries[m_cursor++].redo();
    m_applying = false;
}

void EditorHistory::JumpTo(usize position) {
    if (position > m_entries.size() || m_applying) return;
    while (m_cursor > position) Undo();
    while (m_cursor < position) Redo();
}

void EditorHistory::Clear() {
    m_entries.clear();
    m_cursor = 0;
    m_savedCursor = 0;
    m_txnDepth = 0;
    m_txnLabel.clear();
    m_txnUndo.clear();
    m_txnRedo.clear();
    m_labelCache.clear();
}

void EditorHistory::SetMaxDepth(usize depth) {
    m_maxDepth = depth == 0 ? 1 : depth;
    if (m_entries.size() > m_maxDepth) {
        const usize drop = m_entries.size() - m_maxDepth;
        m_entries.erase(m_entries.begin(), m_entries.begin() + static_cast<isize>(drop));
        if (m_cursor >= drop) m_cursor -= drop; else m_cursor = 0;
        if (m_savedCursor >= 0) {
            m_savedCursor -= static_cast<isize>(drop);
            if (m_savedCursor < 0) m_savedCursor = -1;
        }
        RebuildLabelCache();
    }
}

void EditorHistory::RebuildLabelCache() {
    m_labelCache.clear();
    m_labelCache.reserve(m_entries.size());
    for (const Entry& e : m_entries) m_labelCache.push_back(e.label);
}

}  // namespace Luma::Editor
