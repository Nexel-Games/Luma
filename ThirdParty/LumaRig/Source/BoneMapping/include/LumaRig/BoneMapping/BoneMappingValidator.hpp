// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/BoneMapping/BoneMappingTypes.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <vector>

namespace lrb::bonemapping
{

struct MappingValidationResult
{
    bool valid = true;
    std::vector<diagnostics::DiagnosticMessage> diagnostics;
};

class BoneMappingValidator
{
public:
    static MappingValidationResult Validate(
        const skeleton::WorkingSkeleton& skeleton,
        const BoneMappingConfig& config,
        diagnostics::Logger* logger = nullptr);
};

} // namespace lrb::bonemapping
