// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Diagnostics/Logger.hpp"
#include "LumaRig/Solvers/IKSolverTypes.hpp"

namespace lrb::solvers
{

class TwoBoneIKSolver
{
public:
    static IKSolverResult Solve(
        const skeleton::WorkingSkeleton& skeleton,
        const IKChainConfig& config,
        diagnostics::Logger* logger = nullptr);
};

class CCDIKSolver
{
public:
    static IKSolverResult Solve(
        const skeleton::WorkingSkeleton& skeleton,
        const IKChainConfig& config,
        diagnostics::Logger* logger = nullptr);
};

class FABRIKSolver
{
public:
    static IKSolverResult Solve(
        const skeleton::WorkingSkeleton& skeleton,
        const IKChainConfig& config,
        diagnostics::Logger* logger = nullptr);
};

class IKFKBlender
{
public:
    /// Runs the selected IK solver, blends local rotations with current FK pose via `ikWeight`,
    /// and updates `skeleton` pose matrices.
    static IKSolverResult ApplyBlendedSolve(
        skeleton::WorkingSkeleton& skeleton,
        const IKChainConfig& config,
        IKSolverType solverType,
        diagnostics::Logger* logger = nullptr);
};

} // namespace lrb::solvers
