// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Constraints/ConstraintStack.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace lrb::constraints
{
namespace
{

math::Quat ExtractWorldRotation(const math::Mat4& m) noexcept
{
    math::Vec3 c0(m[0]), c1(m[1]), c2(m[2]);
    const float l0 = glm::length(c0), l1 = glm::length(c1), l2 = glm::length(c2);
    if (l0 < 1e-6f || l1 < 1e-6f || l2 < 1e-6f)
    {
        return math::Quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    return glm::normalize(glm::quat_cast(math::Mat3(c0 / l0, c1 / l1, c2 / l2)));
}

math::Vec3 ExtractWorldScale(const math::Mat4& m) noexcept
{
    return math::Vec3(glm::length(math::Vec3(m[0])), glm::length(math::Vec3(m[1])), glm::length(math::Vec3(m[2])));
}

math::Quat ComputeLookAtWorldRotation(const math::Vec3& forwardDir, const math::Vec3& upRef) noexcept
{
    const float len = glm::length(forwardDir);
    if (len < 1e-6f) return math::Quat(1.0f, 0.0f, 0.0f, 0.0f);
    const math::Vec3 f = forwardDir / len;
    math::Vec3 u = glm::normalize(upRef);
    if (std::abs(glm::dot(f, u)) > 0.999f)
    {
        u = (std::abs(f.y) < 0.9f) ? math::Vec3(0.0f, 1.0f, 0.0f) : math::Vec3(1.0f, 0.0f, 0.0f);
    }
    const math::Vec3 r = glm::normalize(glm::cross(u, f));
    const math::Vec3 orthoU = glm::cross(f, r);
    return glm::normalize(glm::quat_cast(math::Mat3(r, orthoU, f)));
}

} // namespace

ConstraintId ConstraintStack::AddConstraint(RigConstraint constraint)
{
    constraint.id = m_nextId++;
    m_constraints.push_back(std::move(constraint));
    return m_constraints.back().id;
}

bool ConstraintStack::RemoveConstraint(ConstraintId id)
{
    const auto before = m_constraints.size();
    std::erase_if(m_constraints, [id](const RigConstraint& c) { return c.id == id; });
    return m_constraints.size() < before;
}

void ConstraintStack::Clear()
{
    m_constraints.clear();
    m_nextId = 1;
}

const RigConstraint* ConstraintStack::FindConstraint(ConstraintId id) const noexcept
{
    for (const auto& c : m_constraints)
    {
        if (c.id == id) return &c;
    }
    return nullptr;
}

RigConstraint* ConstraintStack::FindConstraintMutable(ConstraintId id) noexcept
{
    for (auto& c : m_constraints)
    {
        if (c.id == id) return &c;
    }
    return nullptr;
}

bool ConstraintStack::HasDependencyCycle(std::vector<ConstraintId>* outOrder) const
{
    // Build bone dependency graph among enabled constraints:
    // If constraint C has sourceBone -> targetBone, then any constraint driving sourceBone must run before C.
    std::vector<const RigConstraint*> enabled;
    for (const auto& c : m_constraints)
    {
        if (c.enabled) enabled.push_back(&c);
    }
    std::stable_sort(enabled.begin(), enabled.end(), [](const RigConstraint* a, const RigConstraint* b) {
        return a->priority < b->priority;
    });

    const std::size_t n = enabled.size();
    std::unordered_map<skeleton::BoneId, std::vector<std::size_t>> boneDrivenBy;
    for (std::size_t i = 0; i < n; ++i)
    {
        if (enabled[i]->targetBoneId != skeleton::kInvalidBoneId)
        {
            boneDrivenBy[enabled[i]->targetBoneId].push_back(i);
        }
    }

    std::vector<std::vector<std::size_t>> adj(n);
    std::vector<int> indegree(n, 0);

    for (std::size_t i = 0; i < n; ++i)
    {
        const auto* c = enabled[i];
        if (c->type == ConstraintType::JointLimit)
        {
            continue;
        }
        if (c->sourceBoneId != skeleton::kInvalidBoneId && c->sourceBoneId == c->targetBoneId)
        {
            return true; // Direct self-cycle
        }
        if (auto it = boneDrivenBy.find(c->sourceBoneId); it != boneDrivenBy.end())
        {
            for (const std::size_t driverIdx : it->second)
            {
                if (driverIdx != i)
                {
                    adj[driverIdx].push_back(i);
                    ++indegree[i];
                }
            }
        }
    }

    std::queue<std::size_t> q;
    for (std::size_t i = 0; i < n; ++i)
    {
        if (indegree[i] == 0) q.push(i);
    }

    std::vector<ConstraintId> order;
    order.reserve(n);
    while (!q.empty())
    {
        const std::size_t u = q.front();
        q.pop();
        order.push_back(enabled[u]->id);
        for (const std::size_t v : adj[u])
        {
            if (--indegree[v] == 0)
            {
                q.push(v);
            }
        }
    }

    if (outOrder)
    {
        *outOrder = order;
    }

    return order.size() != n;
}

ConstraintEvaluationResult ConstraintStack::Evaluate(
    skeleton::WorkingSkeleton& skeleton,
    diagnostics::Logger* logger) const
{
    ConstraintEvaluationResult result;

    std::vector<ConstraintId> order;
    if (HasDependencyCycle(&order))
    {
        result.hasCycle = true;
        if (logger)
        {
            logger->Error(
                "Constraints",
                "Constraint dependency cycle detected; evaluation aborted.",
                "LRB_CONSTRAINT_CYCLE",
                "Remove or disable cyclic constraints.");
        }
        return result;
    }

    result.executionOrder = order;

    for (const ConstraintId cid : order)
    {
        const RigConstraint* c = FindConstraint(cid);
        if (!c || !c->enabled) continue;

        const auto* targetBone = skeleton.FindBone(c->targetBoneId);
        if (!targetBone) continue;

        const float w = math::Clamp(c->weight, 0.0f, 1.0f);
        if (w <= 1e-6f)
        {
            ++result.evaluatedCount;
            continue;
        }

        math::Transform localPose = targetBone->localPoseTransform;

        if (c->type == ConstraintType::JointLimit)
        {
            if (targetBone->jointLimits.enabled)
            {
                math::Vec3 euler = glm::degrees(glm::eulerAngles(glm::normalize(localPose.rotation)));
                euler.x = math::Clamp(euler.x, targetBone->jointLimits.minDegrees.x, targetBone->jointLimits.maxDegrees.x);
                euler.y = math::Clamp(euler.y, targetBone->jointLimits.minDegrees.y, targetBone->jointLimits.maxDegrees.y);
                euler.z = math::Clamp(euler.z, targetBone->jointLimits.minDegrees.z, targetBone->jointLimits.maxDegrees.z);
                const math::Quat clampedRot = glm::normalize(math::Quat(glm::radians(euler)));
                localPose.rotation = glm::normalize(glm::slerp(localPose.rotation, clampedRot, w));
                skeleton.SetLocalPoseTransform(targetBone->id, localPose);
            }
            ++result.evaluatedCount;
            continue;
        }

        const auto* sourceBone = skeleton.FindBone(c->sourceBoneId);
        if (!sourceBone) continue;

        math::Mat4 parentWorld(1.0f);
        math::Quat parentWorldRot(1.0f, 0.0f, 0.0f, 0.0f);
        if (const auto* parent = skeleton.FindBone(targetBone->parentId))
        {
            parentWorld = parent->globalPoseMatrix;
            parentWorldRot = ExtractWorldRotation(parentWorld);
        }
        const math::Mat4 invParentWorld = glm::inverse(parentWorld);

        const math::Vec3 srcWorldPos(sourceBone->globalPoseMatrix[3]);
        const math::Quat srcWorldRot = ExtractWorldRotation(sourceBone->globalPoseMatrix);
        const math::Vec3 srcWorldScale = ExtractWorldScale(sourceBone->globalPoseMatrix);

        switch (c->type)
        {
        case ConstraintType::Position:
        {
            const math::Vec3 desiredWorldPos = srcWorldPos + c->positionOffset;
            const math::Vec3 desiredLocalPos = math::Vec3(invParentWorld * math::Vec4(desiredWorldPos, 1.0f));
            localPose.position = glm::mix(localPose.position, desiredLocalPos, w);
            break;
        }
        case ConstraintType::Rotation:
        {
            const math::Quat desiredWorldRot = glm::normalize(srcWorldRot * c->rotationOffset);
            const math::Quat desiredLocalRot = glm::normalize(glm::inverse(parentWorldRot) * desiredWorldRot);
            localPose.rotation = glm::normalize(glm::slerp(localPose.rotation, desiredLocalRot, w));
            break;
        }
        case ConstraintType::Scale:
        {
            const math::Vec3 desiredScale = (c->space == ConstraintSpace::Local)
                ? sourceBone->localPoseTransform.scale
                : srcWorldScale;
            localPose.scale = glm::mix(localPose.scale, desiredScale, w);
            break;
        }
        case ConstraintType::Parent:
        case ConstraintType::TransformCopy:
        {
            const math::Vec3 desiredWorldPos = srcWorldPos + (srcWorldRot * c->positionOffset);
            const math::Vec3 desiredLocalPos = math::Vec3(invParentWorld * math::Vec4(desiredWorldPos, 1.0f));
            const math::Quat desiredWorldRot = glm::normalize(srcWorldRot * c->rotationOffset);
            const math::Quat desiredLocalRot = glm::normalize(glm::inverse(parentWorldRot) * desiredWorldRot);
            localPose.position = glm::mix(localPose.position, desiredLocalPos, w);
            localPose.rotation = glm::normalize(glm::slerp(localPose.rotation, desiredLocalRot, w));
            if (c->type == ConstraintType::TransformCopy)
            {
                localPose.scale = glm::mix(localPose.scale, sourceBone->localPoseTransform.scale, w);
            }
            break;
        }
        case ConstraintType::Aim:
        case ConstraintType::LookAt:
        {
            const math::Vec3 targetWorldPos(targetBone->globalPoseMatrix[3]);
            const math::Quat desiredWorldRot = ComputeLookAtWorldRotation(srcWorldPos - targetWorldPos, c->upAxis);
            const math::Quat desiredLocalRot = glm::normalize(glm::inverse(parentWorldRot) * desiredWorldRot);
            localPose.rotation = glm::normalize(glm::slerp(localPose.rotation, desiredLocalRot, w));
            break;
        }
        case ConstraintType::Distance:
        {
            const math::Vec3 targetWorldPos(targetBone->globalPoseMatrix[3]);
            const math::Vec3 delta = targetWorldPos - srcWorldPos;
            const float len = glm::length(delta);
            const math::Vec3 dir = (len > 1e-6f) ? (delta / len) : math::Vec3(0.0f, 1.0f, 0.0f);
            const math::Vec3 desiredWorldPos = srcWorldPos + dir * std::max(c->targetDistance, 0.0f);
            const math::Vec3 desiredLocalPos = math::Vec3(invParentWorld * math::Vec4(desiredWorldPos, 1.0f));
            localPose.position = glm::mix(localPose.position, desiredLocalPos, w);
            break;
        }
        case ConstraintType::JointLimit:
            break;
        }

        skeleton.SetLocalPoseTransform(targetBone->id, localPose);
        ++result.evaluatedCount;
    }

    result.success = true;
    return result;
}

} // namespace lrb::constraints
