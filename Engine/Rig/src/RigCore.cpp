// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "Luma/Rig/RigCore.h"

#include "LumaRig/BoneMapping/AutoBoneMapper.hpp"
#include "LumaRig/BoneMapping/BoneMappingTypes.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

namespace Luma::Rig {

BoneMapResult AutoMapHumanoidSmoke(
    const std::vector<std::pair<std::string, int>>& joints) {
    lrb::skeleton::WorkingSkeleton skeleton;

    std::vector<lrb::skeleton::BoneId> ids;
    ids.reserve(joints.size());
    for (const auto& [name, parentIdx] : joints) {
        const lrb::skeleton::BoneId parent =
            (parentIdx >= 0 && parentIdx < static_cast<int>(ids.size()))
                ? ids[static_cast<std::size_t>(parentIdx)]
                : lrb::skeleton::kInvalidBoneId;
        ids.push_back(skeleton.CreateBone(parent, name));
    }

    lrb::bonemapping::BoneMappingConfig config;  // humanoid template by default
    const std::size_t mapped =
        lrb::bonemapping::AutoBoneMapper::AutoMap(skeleton, config,
                                                  /*overwriteExisting=*/true,
                                                  /*logger=*/nullptr);

    BoneMapResult result;
    result.mappedCount = static_cast<int>(mapped);
    result.ok = skeleton.GetBoneCount() == joints.size();
    return result;
}

}  // namespace Luma::Rig
