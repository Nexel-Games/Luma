// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/BoneMapping/BoneMappingTypes.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"
#include "LumaRig/Rig/RigTypes.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

namespace lrb::rig
{

struct RigGenerationSettings
{
    float globalControlScale = 1.0f;
    bool generateRootControl = true;
    bool generatePoleVectors = true;
    bool autoSizeFromSkeletonBounds = true;
};

struct RigGenerationResult
{
    bool success = false;
    ControlRig rig;
};

/// Generates a repeatable, non-destructive ControlRig from a validated WorkingSkeleton and BoneMappingConfig.
class RigGenerator
{
public:
    static RigGenerationResult Generate(
        const skeleton::WorkingSkeleton& skeleton,
        const bonemapping::BoneMappingConfig& mapping,
        const RigGenerationSettings& settings = RigGenerationSettings{},
        diagnostics::Logger* logger = nullptr);
};

} // namespace lrb::rig
