// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Math/MathTypes.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <vector>

namespace lrb::solvers
{

enum class IKSolverType
{
    TwoBone = 0,
    CCD,
    FABRIK
};

[[nodiscard]] inline const char* ToString(IKSolverType type) noexcept
{
    switch (type)
    {
    case IKSolverType::TwoBone: return "Two-Bone Analytical";
    case IKSolverType::CCD:     return "CCD";
    case IKSolverType::FABRIK:  return "FABRIK";
    }
    return "Two-Bone Analytical";
}

struct IKChainConfig
{
    std::vector<skeleton::BoneId> boneIds; // Ordered root -> ... -> endEffector
    math::Vec3 targetPosition{0.0f};
    math::Vec3 poleVectorPosition{0.0f};
    bool usePoleVector = true;
    float ikWeight = 1.0f; // 0 = pure FK, 1 = pure IK
    int maxIterations = 24;
    float tolerance = 1e-4f;
    bool respectJointLimits = false;
};

struct IKSolverResult
{
    bool success = false;
    bool converged = false;
    bool targetUnreachable = false;
    int iterationsUsed = 0;
    float finalError = 0.0f;
    std::vector<math::Quat> solvedLocalRotations;
};

} // namespace lrb::solvers
