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
    if (dot > 0.99999f)
    {
        return math::Quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    if (dot < -0.99999f)
    {
        math::Vec3 axis = glm::cross(math::Vec3(1.0f, 0.0f, 0.0f), u);
        if (glm::length(axis) < 1e-4f)
        {
            axis = glm::cross(math::Vec3(0.0f, 1.0f, 0.0f), u);
        }
        return glm::angleAxis(math::kPi, glm::normalize(axis));
    }
    return glm::normalize(glm::quat(u, v));
}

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

} // namespace

IKSolverResult TwoBoneIKSolver::Solve(
    const skeleton::WorkingSkeleton& skeleton,
    const IKChainConfig& config,
    diagnostics::Logger* logger)
{
    IKSolverResult result;
    if (config.boneIds.size() != 3)
    {
        if (logger)
        {
            logger->Error("Solvers", "TwoBoneIKSolver requires exactly 3 bones (root, mid, end).", "LRB_IK_BAD_CHAIN");
        }
        return result;
    }

    const auto* boneA = skeleton.FindBone(config.boneIds[0]);
    const auto* boneB = skeleton.FindBone(config.boneIds[1]);
    const auto* boneC = skeleton.FindBone(config.boneIds[2]);
    if (!boneA || !boneB || !boneC)
    {
        if (logger)
        {
            logger->Error("Solvers", "TwoBoneIKSolver received invalid bone ID in chain.", "LRB_IK_INVALID_BONE");
        }
        return result;
    }

    const math::Vec3 pA(boneA->globalPoseMatrix[3]);
    const math::Vec3 pB(boneB->globalPoseMatrix[3]);
    const math::Vec3 pC(boneC->globalPoseMatrix[3]);

    const float lenAB = glm::length(pB - pA);
    const float lenBC = glm::length(pC - pB);
    if (lenAB < 1e-5f || lenBC < 1e-5f)
    {
        if (logger)
        {
            logger->Warning("Solvers", "TwoBoneIKSolver encountered degenerate zero-length bone.", "LRB_IK_DEGENERATE");
        }
        return result;
    }

    const math::Vec3 toTarget = config.targetPosition - pA;
    const float rawDist = glm::length(toTarget);
    const float maxReach = lenAB + lenBC;
    const float minReach = std::abs(lenAB - lenBC);

    if (rawDist > maxReach)
    {
        result.targetUnreachable = true;
    }
    const float targetDist = math::Clamp(rawDist, minReach + 1e-4f, maxReach - 1e-4f);
    const math::Vec3 targetDir = (rawDist > 1e-6f) ? (toTarget / rawDist) : math::Vec3(0.0f, -1.0f, 0.0f);

    // Law of cosines for interior angle at A
    const float cosAngleA = math::Clamp(
        (lenAB * lenAB + targetDist * targetDist - lenBC * lenBC) / (2.0f * lenAB * targetDist),
        -1.0f, 1.0f);
    const float angleA = std::acos(cosAngleA);

    // Determine bend plane using pole vector (or current mid-joint offset)
    math::Vec3 poleDir = config.usePoleVector ? (config.poleVectorPosition - pA) : (pB - pA);
    poleDir = poleDir - targetDir * glm::dot(poleDir, targetDir);
    if (glm::length(poleDir) < 1e-5f)
    {
        poleDir = (pB - pA) - targetDir * glm::dot(pB - pA, targetDir);
    }
    if (glm::length(poleDir) < 1e-5f)
    {
        poleDir = glm::cross(targetDir, math::Vec3(1.0f, 0.0f, 0.0f));
        if (glm::length(poleDir) < 1e-5f)
        {
            poleDir = glm::cross(targetDir, math::Vec3(0.0f, 1.0f, 0.0f));
        }
    }
    poleDir = glm::normalize(poleDir);

    const math::Vec3 desiredDirAB = glm::normalize(targetDir * std::cos(angleA) + poleDir * std::sin(angleA));
    const math::Vec3 newPB = pA + desiredDirAB * lenAB;
    const math::Vec3 desiredDirBC = glm::normalize((pA + targetDir * targetDist) - newPB);

    // Compute world rotations
    const math::Quat worldRotA = ExtractWorldRotation(boneA->globalPoseMatrix);
    const math::Quat worldRotB = ExtractWorldRotation(boneB->globalPoseMatrix);

    const math::Quat deltaWorldA = RotationBetween(pB - pA, desiredDirAB);
    const math::Quat newWorldRotA = glm::normalize(deltaWorldA * worldRotA);

    const math::Vec3 rotatedBC = deltaWorldA * (pC - pB);
    const math::Quat deltaWorldB = RotationBetween(rotatedBC, desiredDirBC);
    const math::Quat newWorldRotB = glm::normalize(deltaWorldB * deltaWorldA * worldRotB);

    // Convert world rotations to local rotations
    math::Quat parentWorldA(1.0f, 0.0f, 0.0f, 0.0f);
    if (const auto* parentA = skeleton.FindBone(boneA->parentId))
    {
        parentWorldA = ExtractWorldRotation(parentA->globalPoseMatrix);
    }

    const math::Quat localRotA = glm::normalize(glm::inverse(parentWorldA) * newWorldRotA);
    const math::Quat localRotB = glm::normalize(glm::inverse(newWorldRotA) * newWorldRotB);
    const math::Quat localRotC = boneC->localPoseTransform.rotation;

    const math::Vec3 solvedEndPos = newPB + desiredDirBC * lenBC;
    result.finalError = glm::length(solvedEndPos - config.targetPosition);
    result.iterationsUsed = 1;
    result.converged = (result.finalError <= config.tolerance);
    result.solvedLocalRotations = {localRotA, localRotB, localRotC};
    result.success = true;
    return result;
}

} // namespace lrb::solvers
