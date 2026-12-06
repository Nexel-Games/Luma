// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace lrb::skeleton
{

/// Undo/redo command history for WorkingSkeleton editing operations.
class SkeletonHistory
{
public:
    explicit SkeletonHistory(std::size_t maxEntries = 128);

    /// Executes an edit on `skeleton`; records an undo entry only if `editFn` returns true.
    bool Execute(WorkingSkeleton& skeleton, std::string description, const std::function<bool(WorkingSkeleton&)>& editFn);

    /// Records a pre-captured `before` snapshot against the current `skeleton` state (used for continuous UI drags).
    void RecordSnapshot(std::string description, SkeletonSnapshot before, const WorkingSkeleton& afterSkeleton);

    bool Undo(WorkingSkeleton& skeleton);
    bool Redo(WorkingSkeleton& skeleton);

    [[nodiscard]] bool CanUndo() const noexcept { return !m_undoStack.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !m_redoStack.empty(); }
    [[nodiscard]] std::string GetUndoDescription() const;
    [[nodiscard]] std::string GetRedoDescription() const;

    void Clear();

private:
    struct Entry
    {
        std::string description;
        SkeletonSnapshot before;
        SkeletonSnapshot after;
    };

    std::size_t m_maxEntries;
    std::vector<Entry> m_undoStack;
    std::vector<Entry> m_redoStack;
};

} // namespace lrb::skeleton
