// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Assets/CharacterDocument.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"
#include "LumaRig/Math/MathTypes.hpp"
#include "LumaRig/Math/Transform.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace lrb::skeleton
{

using BoneId = std::uint64_t;
inline constexpr BoneId kInvalidBoneId = 0;

struct JointLimits
{
    bool enabled = false;
    math::Vec3 minDegrees{-45.0f, -45.0f, -45.0f};
    math::Vec3 maxDegrees{ 45.0f,  45.0f,  45.0f};
};

struct BoneNode
{
    BoneId id = kInvalidBoneId;
    BoneId parentId = kInvalidBoneId;
    std::string name;

    math::Transform localBindTransform;
    math::Transform localPoseTransform;
    math::Mat4 globalBindMatrix{1.0f};
    math::Mat4 globalPoseMatrix{1.0f};
    math::Mat4 inverseBindMatrix{1.0f};
    JointLimits jointLimits;
};

struct SkeletonSnapshot
{
    std::vector<BoneNode> bones;
    BoneId nextBoneId = 1;
};

/// Editable, engine-independent working skeleton distinct from the immutable imported source skeleton.
class WorkingSkeleton
{
public:
    WorkingSkeleton() = default;

    void Clear();
    void InitializeFromSource(const assets::SkeletonData& source);

    [[nodiscard]] bool IsEmpty() const noexcept { return m_bones.empty(); }
    [[nodiscard]] std::size_t GetBoneCount() const noexcept { return m_bones.size(); }
    [[nodiscard]] const std::vector<BoneNode>& GetBones() const noexcept { return m_bones; }

    [[nodiscard]] const BoneNode* FindBone(BoneId id) const noexcept;
    [[nodiscard]] BoneNode* FindBoneMutable(BoneId id) noexcept;
    [[nodiscard]] const BoneNode* FindBoneByName(const std::string& name) const noexcept;
    [[nodiscard]] std::vector<BoneId> GetRootBoneIds() const;
    [[nodiscard]] std::vector<BoneId> GetChildBoneIds(BoneId parentId) const;
    [[nodiscard]] bool IsDescendantOf(BoneId candidateChild, BoneId ancestorId) const noexcept;

    // Editing operations
    BoneId CreateBone(BoneId parentId, const std::string& name, const math::Transform& localTransform = math::Transform::Identity());
    bool DeleteBone(BoneId id, bool reparentChildren = false);
    bool RenameBone(BoneId id, const std::string& newName);
    bool ReparentBone(BoneId id, BoneId newParentId);
    BoneId DuplicateBone(BoneId id, bool recursive = true);
    BoneId MirrorBoneX(BoneId id, bool recursive = true);

    bool SetLocalPoseTransform(BoneId id, const math::Transform& transform);
    bool SetJointLimits(BoneId id, const JointLimits& limits);

    void RestoreBindPose();
    void SetCurrentPoseAsBindPose();
    void RecomputeGlobalMatrices();

    [[nodiscard]] bool Validate(diagnostics::Logger* logger = nullptr) const;

    [[nodiscard]] SkeletonSnapshot CaptureSnapshot() const;
    void RestoreSnapshot(const SkeletonSnapshot& snapshot);

private:
    std::string MakeUniqueName(const std::string& baseName) const;
    static std::string ComputeMirroredName(const std::string& name);
    BoneId DuplicateSubtree(BoneId sourceId, BoneId newParentId, bool mirrorX, bool recursive);

    std::vector<BoneNode> m_bones;
    BoneId m_nextBoneId = 1;
};

} // namespace lrb::skeleton
