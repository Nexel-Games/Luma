// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <span>
#include <string>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Rig/BoneMapping.h"

// Rig-based animation retargeting: play a clip authored for one character on any
// other character by routing it through the shared Luma rig slots. Each source
// track's joint maps to a semantic slot (the source rig), and that slot maps to
// the target character's own bone (the target rig) — so a Mixamo clip drives a
// Blender-named skeleton, etc., with no matching bone names required.

namespace Luma::Rig {

// Re-targets `clip` onto `targetSkeleton` through the slot vocabulary shared by
// `sourceSlots` (the clip's skeleton mapping) and `targetSlots` (the character's
// mapping). Rotations and scales transfer per mapped slot; translation transfers
// only for the root/pelvis (other joints keep their target bind, so limb lengths
// are the target's). Tracks whose joint has no slot, or whose slot is unmapped on
// the target, are dropped. `out` is indexed to `targetSkeleton` and ready for
// EvaluateSkeletalLocalPose. Returns false (with `error`) when nothing maps.
bool RetargetClipThroughRig(const LumaSkeletonData& targetSkeleton,
                            std::span<const BoneMappingSlot> sourceSlots,
                            std::span<const BoneMappingSlot> targetSlots,
                            const LumaAnimationClipData& clip, LumaAnimationClipData& out,
                            std::string* error = nullptr);

}  // namespace Luma::Rig
