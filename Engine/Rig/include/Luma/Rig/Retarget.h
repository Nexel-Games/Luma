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

// Re-targets `clip` (authored for `sourceSkeleton`) onto `targetSkeleton`
// through the slot vocabulary shared by `sourceSlots` (the clip's skeleton
// mapping) and `targetSlots` (the character's mapping).
//
// Rotations transfer in model space: each mapped bone takes the source bone's
// rotation away from its bind, applied to the target bind after that bind is
// re-aimed along the source bone's rest direction (toward its mapped child), so
// a T-pose clip drives an A-pose character without folding limbs through the
// body. Leaf slots (hands, head, toes) inherit their parent slot's re-aim.
// Translation transfers only for the pelvis (else root): the source hips'
// model-space offset from bind (honouring armature scale, e.g. Mixamo's 0.01),
// scaled by the hip-height ratio, so the character stays on the ground. Limb
// lengths stay the target's; unmapped target bones keep their bind. `out` is
// indexed to `targetSkeleton` and ready for EvaluateSkeletalLocalPose. Returns
// false (with `error`) when nothing maps.
bool RetargetClipThroughRig(const LumaSkeletonData& sourceSkeleton,
                            const LumaSkeletonData& targetSkeleton,
                            std::span<const BoneMappingSlot> sourceSlots,
                            std::span<const BoneMappingSlot> targetSlots,
                            const LumaAnimationClipData& clip, LumaAnimationClipData& out,
                            std::string* error = nullptr);

}  // namespace Luma::Rig
