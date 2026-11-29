#pragma once

#include <string>
#include <span>
#include <vector>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"

namespace Luma {

bool EvaluateSkeletalLocalPose(const LumaSkeletonData& skeleton,
                               const LumaAnimationClipData* animation, f64 timeSeconds,
                               bool looping, std::vector<Math::Mat4>& localTransforms,
                               std::string* error = nullptr);

// Re-indexes an imported clip from its source skeleton onto a compatible
// target skeleton using joint names and parent names. This allows clips and
// meshes imported as separate assets to share the same rig safely.
bool RetargetAnimationToSkeleton(const LumaSkeletonData& sourceSkeleton,
                                 const LumaSkeletonData& targetSkeleton,
                                 const LumaAnimationClipData& animation,
                                 LumaAnimationClipData& retargeted,
                                 std::string* error = nullptr);

bool BuildSkeletalSkinMatrices(const LumaSkeletonData& skeleton, const LumaSkinBinding& skin,
                               std::span<const Math::Mat4> localTransforms,
                               std::vector<Math::Mat4>& skinMatrices,
                               std::string* error = nullptr);

bool EvaluateSkeletalPose(const LumaSkeletonData& skeleton, const LumaSkinBinding& skin,
                          const LumaAnimationClipData& animation, f64 timeSeconds, bool looping,
                          std::vector<Math::Mat4>& skinMatrices, std::string* error = nullptr);

}  // namespace Luma
