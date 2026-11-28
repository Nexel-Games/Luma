// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Solvers/IKSolvers.hpp"

#include <algorithm>
#include <cmath>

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

math::Quat ClampRotationToLimits(const math::Quat& rot, const skeleton::JointLimits& limits) noexcept
{
    if (!limits.enabled) return rot;
    math::Vec3 eulerDeg = glm::degrees(glm::eulerAngles(glm::normalize(rot)));
    eulerDeg.x = math::Clamp(eulerDeg.x, limits.minDegrees.x, limits.maxDegrees.x);
    eulerDeg.y = math::Clamp(eulerDeg.y, limits.minDegrees.y, limits.maxDegrees.y);
    eulerDeg.z = math::Clamp(eulerDeg.z, limits.minDegrees.z, limits.maxDegrees.z);
    return glm::normalize(math::Quat(glm::radians(eulerDeg)));
}

} // namespace

IKSolverResult CCDIKSolver::Solve(
    const skeleton::WorkingSkeleton& skeleton,
    const IKChainConfig& config,
    diagnostics::Logger* logger)
{
    IKSolverResult result;
    if (config.boneIds.size() < 2)
    {
        if (logger)
        {
            logger->Error("Solvers", "CCDIKSolver requires at least 2 bones in chain.", "LRB_IK_BAD_CHAIN");
        }
        return result;
    }

    for (const auto id : config.boneIds)
    {
        if (!skeleton.FindBone(id))
        {
            if (logger)
            {
                logger->Error("Solvers", "CCDIKSolver received invalid bone ID.", "LRB_IK_INVALID_BONE");
            }
            return result;
        }
    }

    // Solve on a local working copy so Solve() remains const/side-effect free
    skeleton::WorkingSkeleton work = skeleton;
    const std::size_t n = config.boneIds.size();
    const skeleton::BoneId endId = config.boneIds.back();

    const int maxIters = std::max(config.maxIterations, 1);
    for (int iter = 0; iter < maxIters; ++iter)
    {
        result.iterationsUsed = iter + 1;

        for (std::size_t idx = n - 1; idx-- > 0;)
        {
            const skeleton::BoneId jointId = config.boneIds[idx];
            const auto* joint = work.FindBone(jointId);
            const auto* endBone = work.FindBone(endId);
            if (!joint || !endBone) break;

            const math::Vec3 jointPos(joint->globalPoseMatrix[3]);
            const math::Vec3 endPos(endBone->globalPoseMatrix[3]);
            const math::Vec3 toEnd = endPos - jointPos;
            const math::Vec3 toTarget = config.targetPosition - jointPos;

            if (glm::length(toEnd) < 1e-6f || glm::length(toTarget) < 1e-6f)
            {
                continue;
            }

            const math::Quat deltaWorld = RotationBetween(toEnd, toTarget);
            const math::Quat curWorldRot = ExtractWorldRotation(joint->globalPoseMatrix);
            const math::Quat newWorldRot = glm::normalize(deltaWorld * curWorldRot);

            math::Quat parentWorldRot(1.0f, 0.0f, 0.0f, 0.0f);
            if (const auto* parent = work.FindBone(joint->parentId))
            {
                parentWorldRot = ExtractWorldRotation(parent->globalPoseMatrix);
            }

            math::Transform localT = joint->localPoseTransform;
            localT.rotation = glm::normalize(glm::inverse(parentWorldRot) * newWorldRot);
            if (config.respectJointLimits)
            {
                localT.rotation = ClampRotationToLimits(localT.rotation, joint->jointLimits);
            }
            work.SetLocalPoseTransform(jointId, localT);
        }

        const math::Vec3 finalEndPos(work.FindBone(endId)->globalPoseMatrix[3]);
        result.finalError = glm::length(finalEndPos - config.targetPosition);
        if (result.finalError <= config.tolerance)
        {
            result.converged = true;
            break;
        }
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
