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

// Root motion. `rootJoint` is the bone carrying locomotion (the pelvis/hips);
// the caller finds it (e.g. the "pelvis" rig slot, else the skeleton root).

// Horizontal travel of `rootJoint` between two clip times, in the clip's space
// (x, z); y is ignored. Honours looping. Zero on a bad joint/clip. Reads the
// joint's own translation track.
Math::Vec3 SampleRootMotionDelta(const LumaSkeletonData& skeleton,
                                 const LumaAnimationClipData& animation, int rootJoint,
                                 f64 fromTime, f64 toTime, bool looping);

// Horizontal travel of `motionJoint`'s model-space position between two clip
// times (x, z; y ignored), honouring looping. Unlike SampleRootMotionDelta this
// evaluates the whole pose, so it captures travel the clip carries through the
// bone chain, not just the joint's own track. This is the per-frame delta to
// move the actor by (Drive root motion). Zero on a bad joint/clip.
Math::Vec3 SampleRootMotionModelDelta(const LumaSkeletonData& skeleton,
                                      const LumaAnimationClipData& animation, int motionJoint,
                                      f64 fromTime, f64 toTime, bool looping);

// Pins `motionJoint`'s (the hips') model-space horizontal position back to its
// bind position by countering the accumulated travel at the chain's root bone.
// Removes root motion (In-Place / Drive) however it is distributed down the
// chain -- local hips translation, a moving parent, or both. Vertical travel,
// rotation and every other bone are untouched. No-op for an out-of-range joint.
void PinRootMotionInPlace(const LumaSkeletonData& skeleton,
                          std::span<Math::Mat4> localTransforms, int motionJoint);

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
