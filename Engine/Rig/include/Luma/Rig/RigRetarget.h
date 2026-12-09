// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"  // LumaSkeletonData
#include "Luma/Rig/BoneMapping.h"         // BoneMappingSlot
#include "Luma/Rig/Migration.h"           // ReadRigDocument
#include "Luma/Rig/Retarget.h"            // RetargetClipThroughRig

namespace Luma::Rig {

// Loads the Luma-rig slot mapping from the ".lrig" sidecar beside a skeleton
// package file (written at skeletal import). Empty when there is none.
//
// This is the single, engine-level retarget-through-rig entry point shared by
// the editor (ABP preview / blueprint editor) and the runtime
// AnimationBlueprintSystem, so cross-naming retargeting behaves identically in
// Play-in-Editor and in a standalone build.
inline std::vector<BoneMappingSlot> LoadRigSlots(const std::filesystem::path& skeletonPackage) {
    if (skeletonPackage.empty()) return {};
    std::filesystem::path lrig = skeletonPackage;
    lrig.replace_extension(".lrig");
    if (auto migration = ReadRigDocument(lrig)) return std::move(migration->slots);
    return {};
}

// Retargets `clip` onto `targetSkeleton` through the shared Luma rig, using the
// ".lrig" sidecars beside the source and target skeleton packages. This is the
// cross-naming path: the source clip's bones map to semantic slots and those
// slots drive the target character's own bones, so a Mixamo-named clip plays on
// a differently-named skeleton. Returns false (with `error`) when either side
// has no rig mapping, leaving name-based retargeting as the only option.
inline bool RetargetClipThroughRigSidecars(const std::filesystem::path& targetSkeletonPackage,
                                           const LumaSkeletonData& targetSkeleton,
                                           const std::filesystem::path& sourceSkeletonPackage,
                                           const LumaSkeletonData& sourceSkeleton,
                                           const LumaAnimationClipData& clip,
                                           LumaAnimationClipData& out, std::string* error) {
    const std::vector<BoneMappingSlot> targetSlots = LoadRigSlots(targetSkeletonPackage);
    const std::vector<BoneMappingSlot> sourceSlots = LoadRigSlots(sourceSkeletonPackage);
    if (sourceSlots.empty() || targetSlots.empty()) {
        if (error != nullptr)
            *error = "Rig retargeting needs a Luma rig on both the clip's skeleton and the character.";
        return false;
    }
    return RetargetClipThroughRig(sourceSkeleton, targetSkeleton, sourceSlots, targetSlots, clip,
                                  out, error);
}

}  // namespace Luma::Rig
