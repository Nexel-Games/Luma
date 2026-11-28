// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Solvers/IKSolvers.hpp"

namespace lrb::solvers
{

IKSolverResult IKFKBlender::ApplyBlendedSolve(
    skeleton::WorkingSkeleton& skeleton,
    const IKChainConfig& config,
    IKSolverType solverType,
    diagnostics::Logger* logger)
{
    IKSolverResult result;
    switch (solverType)
    {
    case IKSolverType::TwoBone:
        result = TwoBoneIKSolver::Solve(skeleton, config, logger);
        break;
    case IKSolverType::CCD:
        result = CCDIKSolver::Solve(skeleton, config, logger);
        break;
    case IKSolverType::FABRIK:
        result = FABRIKSolver::Solve(skeleton, config, logger);
        break;
    }

    if (!result.success)
    {
        return result;
    }

    const float w = math::Clamp(config.ikWeight, 0.0f, 1.0f);
    for (std::size_t i = 0; i < config.boneIds.size() && i < result.solvedLocalRotations.size(); ++i)
    {
        const auto* bone = skeleton.FindBone(config.boneIds[i]);
        if (!bone) continue;

        math::Transform t = bone->localPoseTransform;
        t.rotation = glm::normalize(glm::slerp(t.rotation, result.solvedLocalRotations[i], w));
        skeleton.SetLocalPoseTransform(config.boneIds[i], t);
    }

    return result;
}

} // namespace lrb::solvers
