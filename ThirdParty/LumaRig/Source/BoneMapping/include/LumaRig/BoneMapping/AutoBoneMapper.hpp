// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/BoneMapping/BoneMappingTypes.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <cstddef>

namespace lrb::bonemapping
{

/// Heuristic semantic bone auto-mapper considering bone names, prefixes, hierarchy, and X-symmetry.
class AutoBoneMapper
{
public:
    /// Populates unassigned (or all if `overwriteExisting` is true) slots in `config` from `skeleton`.
    /// Returns the number of slots newly mapped. Does not modify `skeleton`.
    static std::size_t AutoMap(
        const skeleton::WorkingSkeleton& skeleton,
        BoneMappingConfig& config,
        bool overwriteExisting = true,
        diagnostics::Logger* logger = nullptr);
};

} // namespace lrb::bonemapping
