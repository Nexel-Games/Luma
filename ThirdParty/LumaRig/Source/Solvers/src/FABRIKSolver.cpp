// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Solvers/IKSolvers.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace lrb::solvers
{
namespace
{

math::Quat RotationBetween(const math::Vec3& from, const math::Vec3& to) noexcept
{
    const float fLen = glm::length(from);
    const float tLen = glm::length(to);
    if (fLen < 1e-6f || tLen < 1e-6f)
    {
        return math::Quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    const math::Vec3 u = from / fLen;
    const math::Vec3 v = to / tLen;
    const float dot = math::Clamp(glm::dot(u, v), -1.0f, 1.0f);
    if (dot > 0.99999f) return math::Quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (dot < -0.99999f)
    {
        math::Vec3 axis = glm::cross(math::Vec3(1.0f, 0.0f, 0.0f), u);
        if (glm::length(axis) < 1e-4f) axis = glm::cross(math::Vec3(0.0f, 1.0f, 0.0f), u);
        return glm::angleAxis(math::kPi, glm::normalize(axis));
    }
    return glm::normalize(glm::quat(u, v));
}

math::Quat ExtractWorldRotation(const math::Mat4& m) noexcept
{
    math::Vec3 c0(m[0]), c1(m[1]), c2(m[2]);
    const float l0 = glm::length(c0), l1 = glm::length(c1), l2 = glm::length(c2);
    if (l0 < 1e-6f || l1 < 1e-6f || l2 < 1e-6f) return math::Quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::normalize(glm::quat_cast(math::Mat3(c0 / l0, c1 / l1, c2 / l2)));
}

} // namespace

IKSolverResult FABRIKSolver::Solve(
    const skeleton::WorkingSkeleton& skeleton,
    const IKChainConfig& config,
    diagnostics::Logger* logger)
{
    IKSolverResult result;
    const std::size_t n = config.boneIds.size();
    if (n < 2)
    {
        if (logger)
        {
            logger->Error("Solvers", "FABRIKSolver requires at least 2 bones in chain.", "LRB_IK_BAD_CHAIN");
        }
        return result;
    }

    std::vector<math::Vec3> positions(n);
    std::vector<float> lengths(n - 1);
    float totalLength = 0.0f;

    for (std::size_t i = 0; i < n; ++i)
    {
        const auto* bone = skeleton.FindBone(config.boneIds[i]);
        if (!bone)
        {
            if (logger)
            {
                logger->Error("Solvers", "FABRIKSolver received invalid bone ID.", "LRB_IK_INVALID_BONE");
            }
            return result;
        }
        positions[i] = math::Vec3(bone->globalPoseMatrix[3]);
    }

    for (std::size_t i = 0; i + 1 < n; ++i)
    {
        lengths[i] = glm::length(positions[i + 1] - positions[i]);
        totalLength += lengths[i];
    }

    if (totalLength < 1e-5f)
    {
        if (logger)
        {
            logger->Warning("Solvers", "FABRIKSolver encountered zero-length chain.", "LRB_IK_DEGENERATE");
        }
        return result;
    }

    const math::Vec3 rootOrigin = positions[0];
    const float rootToTargetDist = glm::length(config.targetPosition - rootOrigin);

    if (rootToTargetDist > totalLength)
    {
        result.targetUnreachable = true;
        const math::Vec3 dir = glm::normalize(config.targetPosition - rootOrigin);
        for (std::size_t i = 0; i + 1 < n; ++i)
        {
            positions[i + 1] = positions[i] + dir * lengths[i];
        }
        result.iterationsUsed = 1;
    }
    else
    {
        const int maxIters = std::max(config.maxIterations, 1);
        for (int iter = 0; iter < maxIters; ++iter)
        {
            result.iterationsUsed = iter + 1;

            // Backward pass: end effector -> root
            positions.back() = config.targetPosition;
            for (std::size_t i = n - 1; i-- > 0;)
            {
                const math::Vec3 diff = positions[i] - positions[i + 1];
                const float d = glm::length(diff);
                const math::Vec3 dir = (d > 1e-6f) ? (diff / d) : math::Vec3(0.0f, 1.0f, 0.0f);
                positions[i] = positions[i + 1] + dir * lengths[i];
            }

            // Forward pass: root -> end effector
            positions[0] = rootOrigin;
            for (std::size_t i = 0; i + 1 < n; ++i)
            {
                const math::Vec3 diff = positions[i + 1] - positions[i];
                const float d = glm::length(diff);
                const math::Vec3 dir = (d > 1e-6f) ? (diff / d) : math::Vec3(0.0f, -1.0f, 0.0f);
                positions[i + 1] = positions[i] + dir * lengths[i];
            }

            if (glm::length(positions.back() - config.targetPosition) <= config.tolerance)
            {
                result.converged = true;
                break;
            }
        }
    }

    result.finalError = glm::length(positions.back() - config.targetPosition);

    // Convert solved world positions back to local rotations
    skeleton::WorkingSkeleton work = skeleton;
    for (std::size_t i = 0; i + 1 < n; ++i)
    {
        const skeleton::BoneId boneId = config.boneIds[i];
        const skeleton::BoneId nextId = config.boneIds[i + 1];
        const auto* bone = work.FindBone(boneId);
        const auto* nextBone = work.FindBone(nextId);
        if (!bone || !nextBone) break;

        const math::Vec3 curDir = math::Vec3(nextBone->globalPoseMatrix[3]) - math::Vec3(bone->globalPoseMatrix[3]);
        const math::Vec3 targetDir = positions[i + 1] - positions[i];

        const math::Quat deltaWorld = RotationBetween(curDir, targetDir);
        const math::Quat curWorldRot = ExtractWorldRotation(bone->globalPoseMatrix);
        const math::Quat newWorldRot = glm::normalize(deltaWorld * curWorldRot);

        math::Quat parentWorldRot(1.0f, 0.0f, 0.0f, 0.0f);
        if (const auto* parent = work.FindBone(bone->parentId))
        {
            parentWorldRot = ExtractWorldRotation(parent->globalPoseMatrix);
        }

        math::Transform localT = bone->localPoseTransform;
        localT.rotation = glm::normalize(glm::inverse(parentWorldRot) * newWorldRot);
        work.SetLocalPoseTransform(boneId, localT);
    }

    result.solvedLocalRotations.reserve(n);
    for (const auto id : config.boneIds)
    {
        result.solvedLocalRotations.push_back(work.FindBone(id)->localPoseTransform.rotation);
    }
    result.success = true;
    return result;
}

} // namespace lrb::solvers
