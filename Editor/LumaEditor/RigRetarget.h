// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"  // LumaSkeletonData
#include "Luma/Rig/RigRetarget.h"         // Rig::RetargetClipThroughRigSidecars (the shared impl)

namespace Luma::Editor {

// Thin editor-side aliases for the engine-level retarget-through-rig helpers
// (now in Luma/Rig/RigRetarget.h). Kept so existing editor call sites compile
// unchanged while editor and runtime share ONE retarget implementation.

inline std::vector<Rig::BoneMappingSlot> LoadRigSlots(const std::filesystem::path& skeletonPackage) {
    return Rig::LoadRigSlots(skeletonPackage);
}

inline bool RetargetClipThroughRigSidecars(const std::filesystem::path& targetSkeletonPackage,
                                           const LumaSkeletonData& targetSkeleton,
                                           const std::filesystem::path& sourceSkeletonPackage,
                                           const LumaSkeletonData& sourceSkeleton,
                                           const LumaAnimationClipData& clip,
                                           LumaAnimationClipData& out, std::string* error) {
    return Rig::RetargetClipThroughRigSidecars(targetSkeletonPackage, targetSkeleton,
                                               sourceSkeletonPackage, sourceSkeleton, clip, out,
                                               error);
}

}  // namespace Luma::Editor
