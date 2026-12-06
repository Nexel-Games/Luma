// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <algorithm>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace lrb::skeleton
{

void WorkingSkeleton::Clear()
{
    m_bones.clear();
    m_nextBoneId = 1;
}

void WorkingSkeleton::InitializeFromSource(const assets::SkeletonData& source)
{
    Clear();
    if (source.bones.empty())
    {
        return;
    }

    m_bones.reserve(source.bones.size());
    std::vector<BoneId> indexToId(source.bones.size(), kInvalidBoneId);

    for (std::size_t i = 0; i < source.bones.size(); ++i)
    {
        indexToId[i] = m_nextBoneId++;
    }

    for (std::size_t i = 0; i < source.bones.size(); ++i)
    {
        const auto& src = source.bones[i];
        BoneNode node;
        node.id = indexToId[i];
        node.parentId = (src.parentIndex != assets::kInvalidBoneIndex && src.parentIndex < indexToId.size())
            ? indexToId[src.parentIndex]
            : kInvalidBoneId;
        node.name = src.name;
        node.localBindTransform = src.localBindTransform;
        node.localPoseTransform = src.localBindTransform;
        node.globalBindMatrix = src.globalBindMatrix;
        node.globalPoseMatrix = src.globalBindMatrix;
        node.inverseBindMatrix = src.inverseBindMatrix;
        m_bones.push_back(std::move(node));
    }

    RecomputeGlobalMatrices();
}

const BoneNode* WorkingSkeleton::FindBone(BoneId id) const noexcept
{
    if (id == kInvalidBoneId) return nullptr;
    for (const auto& bone : m_bones)
    {
        if (bone.id == id) return &bone;
    }
    return nullptr;
}

BoneNode* WorkingSkeleton::FindBoneMutable(BoneId id) noexcept
{
    if (id == kInvalidBoneId) return nullptr;
    for (auto& bone : m_bones)
    {
        if (bone.id == id) return &bone;
    }
    return nullptr;
}

const BoneNode* WorkingSkeleton::FindBoneByName(const std::string& name) const noexcept
{
    for (const auto& bone : m_bones)
    {
        if (bone.name == name) return &bone;
    }
    return nullptr;
}

std::vector<BoneId> WorkingSkeleton::GetRootBoneIds() const
{
    std::vector<BoneId> roots;
    for (const auto& bone : m_bones)
    {
        if (bone.parentId == kInvalidBoneId)
        {
            roots.push_back(bone.id);
        }
    }
    return roots;
}

std::vector<BoneId> WorkingSkeleton::GetChildBoneIds(BoneId parentId) const
{
    std::vector<BoneId> children;
    for (const auto& bone : m_bones)
    {
        if (bone.parentId == parentId)
        {
            children.push_back(bone.id);
        }
    }
    return children;
}

bool WorkingSkeleton::IsDescendantOf(BoneId candidateChild, BoneId ancestorId) const noexcept
{
    if (candidateChild == kInvalidBoneId || ancestorId == kInvalidBoneId)
    {
        return false;
    }
    BoneId cur = candidateChild;
    std::size_t safety = 0;
    while (cur != kInvalidBoneId && safety <= m_bones.size())
    {
        const BoneNode* node = FindBone(cur);
        if (!node) return false;
        if (node->parentId == ancestorId) return true;
        cur = node->parentId;
        ++safety;
    }
    return false;
}

BoneId WorkingSkeleton::CreateBone(BoneId parentId, const std::string& name, const math::Transform& localTransform)
{
    if (parentId != kInvalidBoneId && !FindBone(parentId))
    {
        return kInvalidBoneId;
    }

    BoneNode node;
    node.id = m_nextBoneId++;
    node.parentId = parentId;
    node.name = MakeUniqueName(name.empty() ? "Bone" : name);
    node.localBindTransform = localTransform;
    node.localPoseTransform = localTransform;
    m_bones.push_back(std::move(node));

    RecomputeGlobalMatrices();
    if (BoneNode* created = FindBoneMutable(m_bones.back().id))
    {
        created->inverseBindMatrix = glm::inverse(created->globalBindMatrix);
    }
    return m_bones.back().id;
}

bool WorkingSkeleton::DeleteBone(BoneId id, bool reparentChildren)
{
    const BoneNode* target = FindBone(id);
    if (!target)
    {
        return false;
    }

    const BoneId targetParent = target->parentId;
    if (reparentChildren)
    {
        for (auto& bone : m_bones)
        {
            if (bone.parentId == id)
            {
                bone.parentId = targetParent;
            }
        }
        std::erase_if(m_bones, [id](const BoneNode& b) { return b.id == id; });
    }
    else
    {
        std::unordered_set<BoneId> toDelete;
        toDelete.insert(id);
        bool added = true;
        while (added)
        {
            added = false;
            for (const auto& bone : m_bones)
            {
                if (!toDelete.contains(bone.id) && toDelete.contains(bone.parentId))
                {
                    toDelete.insert(bone.id);
                    added = true;
                }
            }
        }
        std::erase_if(m_bones, [&toDelete](const BoneNode& b) { return toDelete.contains(b.id); });
    }

    RecomputeGlobalMatrices();
    return true;
}

bool WorkingSkeleton::RenameBone(BoneId id, const std::string& newName)
{
    if (newName.empty())
    {
        return false;
    }
    BoneNode* node = FindBoneMutable(id);
    if (!node || node->name == newName)
    {
        return false;
    }
    node->name = newName;
    return true;
}

bool WorkingSkeleton::ReparentBone(BoneId id, BoneId newParentId)
{
    BoneNode* node = FindBoneMutable(id);
    if (!node || id == newParentId || node->parentId == newParentId)
    {
        return false;
    }
    if (newParentId != kInvalidBoneId && !FindBone(newParentId))
    {
        return false;
    }
    if (newParentId != kInvalidBoneId && IsDescendantOf(newParentId, id))
    {
        return false; // Prevent hierarchy cycle
    }

    node->parentId = newParentId;
    RecomputeGlobalMatrices();
    return true;
}

BoneId WorkingSkeleton::DuplicateBone(BoneId id, bool recursive)
{
    const BoneNode* src = FindBone(id);
    if (!src)
    {
        return kInvalidBoneId;
    }
    const BoneId created = DuplicateSubtree(id, src->parentId, false, recursive);
    RecomputeGlobalMatrices();
    return created;
}

BoneId WorkingSkeleton::MirrorBoneX(BoneId id, bool recursive)
{
    const BoneNode* src = FindBone(id);
    if (!src)
    {
        return kInvalidBoneId;
    }
    const BoneId created = DuplicateSubtree(id, src->parentId, true, recursive);
    RecomputeGlobalMatrices();
    return created;
}

bool WorkingSkeleton::SetLocalPoseTransform(BoneId id, const math::Transform& transform)
{
    BoneNode* node = FindBoneMutable(id);
    if (!node)
    {
        return false;
    }
    node->localPoseTransform = transform;
    RecomputeGlobalMatrices();
    return true;
}

bool WorkingSkeleton::SetJointLimits(BoneId id, const JointLimits& limits)
{
    BoneNode* node = FindBoneMutable(id);
    if (!node)
    {
        return false;
    }
    node->jointLimits = limits;
    return true;
}

void WorkingSkeleton::RestoreBindPose()
{
    for (auto& bone : m_bones)
    {
        bone.localPoseTransform = bone.localBindTransform;
    }
    RecomputeGlobalMatrices();
}

void WorkingSkeleton::SetCurrentPoseAsBindPose()
{
    RecomputeGlobalMatrices();
    for (auto& bone : m_bones)
    {
        bone.localBindTransform = bone.localPoseTransform;
        bone.globalBindMatrix = bone.globalPoseMatrix;
        bone.inverseBindMatrix = glm::inverse(bone.globalBindMatrix);
    }
}

void WorkingSkeleton::RecomputeGlobalMatrices()
{
    std::unordered_map<BoneId, std::size_t> idToIndex;
    idToIndex.reserve(m_bones.size());
    for (std::size_t i = 0; i < m_bones.size(); ++i)
    {
        idToIndex[m_bones[i].id] = i;
    }

    std::vector<std::vector<std::size_t>> childrenByIndex(m_bones.size());
    std::vector<std::size_t> rootIndices;
    for (std::size_t i = 0; i < m_bones.size(); ++i)
    {
        const BoneId pid = m_bones[i].parentId;
        if (pid == kInvalidBoneId || !idToIndex.contains(pid))
        {
            rootIndices.push_back(i);
        }
        else
        {
            childrenByIndex[idToIndex[pid]].push_back(i);
        }
    }

    std::function<void(std::size_t, const math::Mat4&, const math::Mat4&)> propagate =
        [&](std::size_t idx, const math::Mat4& parentBind, const math::Mat4& parentPose) {
            auto& bone = m_bones[idx];
            bone.globalBindMatrix = parentBind * bone.localBindTransform.ToMatrix();
            bone.globalPoseMatrix = parentPose * bone.localPoseTransform.ToMatrix();
            for (const std::size_t childIdx : childrenByIndex[idx])
            {
                propagate(childIdx, bone.globalBindMatrix, bone.globalPoseMatrix);
            }
        };

    for (const std::size_t rootIdx : rootIndices)
    {
        propagate(rootIdx, math::Mat4(1.0f), math::Mat4(1.0f));
    }
}

bool WorkingSkeleton::Validate(diagnostics::Logger* logger) const
{
    bool valid = true;
    std::unordered_set<BoneId> seenIds;
    std::unordered_set<std::string> seenNames;

    for (const auto& bone : m_bones)
    {
        if (bone.id == kInvalidBoneId || !seenIds.insert(bone.id).second)
        {
            valid = false;
            if (logger)
            {
                logger->Error("Skeleton", "Duplicate or invalid bone ID detected for '" + bone.name + "'.", "LRB_SKEL_BAD_ID");
            }
        }
        if (!seenNames.insert(bone.name).second && logger)
        {
            logger->Warning("Skeleton", "Duplicate bone name '" + bone.name + "'.", "LRB_SKEL_DUP_NAME");
        }
        if (bone.parentId != kInvalidBoneId && !FindBone(bone.parentId))
        {
            valid = false;
            if (logger)
            {
                logger->Error("Skeleton", "Bone '" + bone.name + "' references missing parent ID.", "LRB_SKEL_MISSING_PARENT");
            }
        }
        if (bone.parentId == bone.id || IsDescendantOf(bone.parentId, bone.id))
        {
            valid = false;
            if (logger)
            {
                logger->Error("Skeleton", "Hierarchy cycle detected involving bone '" + bone.name + "'.", "LRB_SKEL_CYCLE");
            }
        }
    }

    if (valid && logger)
    {
        logger->Info("Skeleton", "Skeleton validation passed (" + std::to_string(m_bones.size()) + " bones).");
    }
    return valid;
}

SkeletonSnapshot WorkingSkeleton::CaptureSnapshot() const
{
    return SkeletonSnapshot{m_bones, m_nextBoneId};
}

void WorkingSkeleton::RestoreSnapshot(const SkeletonSnapshot& snapshot)
{
    m_bones = snapshot.bones;
    m_nextBoneId = snapshot.nextBoneId;
    RecomputeGlobalMatrices();
}

std::string WorkingSkeleton::MakeUniqueName(const std::string& baseName) const
{
    if (!FindBoneByName(baseName))
    {
        return baseName;
    }
    for (int suffix = 1; suffix < 10000; ++suffix)
    {
        const std::string candidate = baseName + "_" + std::to_string(suffix);
        if (!FindBoneByName(candidate))
        {
            return candidate;
        }
    }
    return baseName + "_copy";
}

std::string WorkingSkeleton::ComputeMirroredName(const std::string& name)
{
    auto replacePair = [](std::string& s, const std::string& a, const std::string& b) -> bool {
        if (auto pos = s.find(a); pos != std::string::npos)
        {
            s.replace(pos, a.size(), b);
            return true;
        }
        if (auto pos = s.find(b); pos != std::string::npos)
        {
            s.replace(pos, b.size(), a);
            return true;
        }
        return false;
    };

    std::string out = name;
    if (replacePair(out, "Left", "Right")) return out;
    if (replacePair(out, "left", "right")) return out;
    if (replacePair(out, "_L", "_R")) return out;
    if (replacePair(out, ".L", ".R")) return out;
    if (replacePair(out, "_l", "_r")) return out;
    return out + "_Mirrored";
}

BoneId WorkingSkeleton::DuplicateSubtree(BoneId sourceId, BoneId newParentId, bool mirrorX, bool recursive)
{
    const BoneNode* src = FindBone(sourceId);
    if (!src)
    {
        return kInvalidBoneId;
    }

    BoneNode copy = *src;
    copy.id = m_nextBoneId++;
    copy.parentId = newParentId;
    copy.name = MakeUniqueName(mirrorX ? ComputeMirroredName(src->name) : (src->name + "_Copy"));

    if (mirrorX)
    {
        auto mirrorTransform = [](math::Transform& t) {
            t.position.x = -t.position.x;
            t.rotation = math::Quat(t.rotation.w, t.rotation.x, -t.rotation.y, -t.rotation.z);
        };
        mirrorTransform(copy.localBindTransform);
        mirrorTransform(copy.localPoseTransform);
    }

    const BoneId copyId = copy.id;
    const auto childIds = recursive ? GetChildBoneIds(sourceId) : std::vector<BoneId>{};
    m_bones.push_back(std::move(copy));

    for (const BoneId childId : childIds)
    {
        DuplicateSubtree(childId, copyId, mirrorX, true);
    }

    return copyId;
}

} // namespace lrb::skeleton
