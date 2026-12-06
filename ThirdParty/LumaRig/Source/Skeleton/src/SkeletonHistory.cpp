// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Skeleton/SkeletonHistory.hpp"

#include <utility>

namespace lrb::skeleton
{

SkeletonHistory::SkeletonHistory(std::size_t maxEntries)
    : m_maxEntries(maxEntries > 0 ? maxEntries : 1)
{
}

bool SkeletonHistory::Execute(
    WorkingSkeleton& skeleton,
    std::string description,
    const std::function<bool(WorkingSkeleton&)>& editFn)
{
    SkeletonSnapshot before = skeleton.CaptureSnapshot();
    if (!editFn(skeleton))
    {
        return false;
    }
    RecordSnapshot(std::move(description), std::move(before), skeleton);
    return true;
}

void SkeletonHistory::RecordSnapshot(
    std::string description,
    SkeletonSnapshot before,
    const WorkingSkeleton& afterSkeleton)
{
    if (m_undoStack.size() >= m_maxEntries)
    {
        m_undoStack.erase(m_undoStack.begin());
    }
    m_undoStack.push_back(Entry{
        std::move(description),
        std::move(before),
        afterSkeleton.CaptureSnapshot()
    });
    m_redoStack.clear();
}

bool SkeletonHistory::Undo(WorkingSkeleton& skeleton)
{
    if (m_undoStack.empty())
    {
        return false;
    }
    Entry entry = std::move(m_undoStack.back());
    m_undoStack.pop_back();
    skeleton.RestoreSnapshot(entry.before);
    m_redoStack.push_back(std::move(entry));
    return true;
}

bool SkeletonHistory::Redo(WorkingSkeleton& skeleton)
{
    if (m_redoStack.empty())
    {
        return false;
    }
    Entry entry = std::move(m_redoStack.back());
    m_redoStack.pop_back();
    skeleton.RestoreSnapshot(entry.after);
    m_undoStack.push_back(std::move(entry));
    return true;
}

std::string SkeletonHistory::GetUndoDescription() const
{
    return m_undoStack.empty() ? std::string{} : m_undoStack.back().description;
}

std::string SkeletonHistory::GetRedoDescription() const
{
    return m_redoStack.empty() ? std::string{} : m_redoStack.back().description;
}

void SkeletonHistory::Clear()
{
    m_undoStack.clear();
    m_redoStack.clear();
}

} // namespace lrb::skeleton
