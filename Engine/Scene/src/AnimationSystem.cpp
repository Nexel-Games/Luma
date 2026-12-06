#include "Luma/Scene/AnimationSystem.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "Luma/Math/Transform.h"

namespace Luma {
namespace {

bool Fail(std::string* error, const char* message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

bool IsFinite(const Math::Mat4& matrix) {
    for (f32 value : matrix.m) {
        if (!std::isfinite(value)) {
            return false;
        }
    }
    return true;
}

Math::Vec3 Sample(const std::vector<LumaAnimationVectorKey>& keys, f64 time, Math::Vec3 fallback) {
    if (keys.empty()) {
        return fallback;
    }
    const auto upper = std::upper_bound(keys.begin(), keys.end(), time,
                                        [](f64 value, const LumaAnimationVectorKey& key) {
                                            return value < key.timeSeconds;
                                        });
    if (upper == keys.begin()) {
        return upper->value;
    }
    if (upper == keys.end()) {
        return keys.back().value;
    }
    const LumaAnimationVectorKey& right = *upper;
    const LumaAnimationVectorKey& left = *(upper - 1);
    const f32 amount = static_cast<f32>((time - left.timeSeconds) /
                                        (right.timeSeconds - left.timeSeconds));
    return left.value + (right.value - left.value) * amount;
}

Math::Quat Sample(const std::vector<LumaAnimationRotationKey>& keys, f64 time,
                  Math::Quat fallback) {
    if (keys.empty()) {
        return fallback;
    }
    const auto upper = std::upper_bound(keys.begin(), keys.end(), time,
                                        [](f64 value, const LumaAnimationRotationKey& key) {
                                            return value < key.timeSeconds;
                                        });
    if (upper == keys.begin()) {
        return upper->value;
    }
    if (upper == keys.end()) {
        return keys.back().value;
    }
    const LumaAnimationRotationKey& right = *upper;
    const LumaAnimationRotationKey& left = *(upper - 1);
    const f32 amount = static_cast<f32>((time - left.timeSeconds) /
                                        (right.timeSeconds - left.timeSeconds));
    return Math::Slerp(left.value, right.value, amount);
}

}  // namespace

bool EvaluateSkeletalPose(const LumaSkeletonData& skeleton, const LumaSkinBinding& skin,
                          const LumaAnimationClipData& animation, f64 timeSeconds, bool looping,
                          std::vector<Math::Mat4>& skinMatrices, std::string* error) {
    if (error != nullptr) error->clear();
    if (skin.skeletonAsset != animation.skeletonAsset ||
        skin.inverseBindMatrices.size() != skeleton.joints.size()) {
        return Fail(error, "Animation and skin binding do not reference the same skeleton");
    }
    std::vector<Math::Mat4> localTransforms;
    if (!EvaluateSkeletalLocalPose(skeleton, &animation, timeSeconds, looping, localTransforms, error)) {
        return false;
    }
    return BuildSkeletalSkinMatrices(skeleton, skin, localTransforms, skinMatrices, error);
}

bool RetargetAnimationToSkeleton(const LumaSkeletonData& sourceSkeleton,
                                 const LumaSkeletonData& targetSkeleton,
                                 const LumaAnimationClipData& animation,
                                 LumaAnimationClipData& retargeted,
                                 std::string* error) {
    if (error != nullptr) error->clear();
    std::string validationError;
    if (!sourceSkeleton.IsValid(&validationError)) {
        if (error != nullptr) *error = "Source skeleton is invalid: " + validationError;
        return false;
    }
    if (!targetSkeleton.IsValid(&validationError)) {
        if (error != nullptr) *error = "Target skeleton is invalid: " + validationError;
        return false;
    }
    if (!animation.IsValidForJointCount(sourceSkeleton.joints.size(), &validationError)) {
        if (error != nullptr) *error = "Animation does not match its source skeleton: " + validationError;
        return false;
    }

    std::unordered_map<std::string, u32> targetJoints;
    targetJoints.reserve(targetSkeleton.joints.size());
    for (u32 index = 0; index < targetSkeleton.joints.size(); ++index) {
        if (!targetJoints.emplace(targetSkeleton.joints[index].name, index).second) {
            if (error != nullptr) *error = "Target skeleton has duplicate joint names";
            return false;
        }
    }
    retargeted = animation;
    for (LumaAnimationTrack& track : retargeted.tracks) {
        if (track.jointIndex >= sourceSkeleton.joints.size()) {
            if (error != nullptr) *error = "Animation track references a missing source joint";
            return false;
        }
        const LumaJoint& sourceJoint = sourceSkeleton.joints[track.jointIndex];
        const auto target = targetJoints.find(sourceJoint.name);
        if (target == targetJoints.end()) {
            if (error != nullptr) *error = "Target rig is missing animated joint '" + sourceJoint.name + "'";
            return false;
        }
        const LumaJoint& targetJoint = targetSkeleton.joints[target->second];
        const std::string sourceParent = sourceJoint.parentIndex < 0
            ? std::string{} : sourceSkeleton.joints[static_cast<usize>(sourceJoint.parentIndex)].name;
        const std::string targetParent = targetJoint.parentIndex < 0
            ? std::string{} : targetSkeleton.joints[static_cast<usize>(targetJoint.parentIndex)].name;
        if (sourceParent != targetParent) {
            if (error != nullptr)
                *error = "Joint '" + sourceJoint.name + "' has a different parent in the target rig";
            return false;
        }
        track.jointIndex = target->second;
    }
    return true;
}

bool EvaluateSkeletalLocalPose(const LumaSkeletonData& skeleton,
                               const LumaAnimationClipData* animation, f64 timeSeconds,
                               bool looping, std::vector<Math::Mat4>& localTransforms,
                               std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    std::string validationError;
    if (!skeleton.IsValid(&validationError)) {
        if (error != nullptr) *error = validationError;
        return false;
    }
    if (!std::isfinite(timeSeconds)) {
        return Fail(error, "Animation playback time is not finite");
    }

    f64 sampleTime = timeSeconds;
    if (animation != nullptr) {
        if (!animation->IsValidForJointCount(skeleton.joints.size(), &validationError)) {
            if (error != nullptr) *error = validationError;
            return false;
        }
        if (looping && animation->durationSeconds > 0.0) {
            sampleTime = std::fmod(sampleTime, animation->durationSeconds);
            if (sampleTime < 0.0) sampleTime += animation->durationSeconds;
        } else {
            sampleTime = std::clamp(sampleTime, 0.0, animation->durationSeconds);
        }
    }

    std::vector<const LumaAnimationTrack*> tracks(skeleton.joints.size(), nullptr);
    if (animation != nullptr) {
        for (const LumaAnimationTrack& track : animation->tracks) {
            tracks[track.jointIndex] = &track;
        }
    }
    localTransforms.resize(skeleton.joints.size());
    for (usize index = 0; index < skeleton.joints.size(); ++index) {
        const LumaJoint& joint = skeleton.joints[index];
        Math::Vec3 translation, scale;
        Math::Quat rotation;
        if (!Math::DecomposeTRS(joint.localBindTransform, translation, rotation, scale)) {
            return Fail(error, "Skeleton bind transform cannot be decomposed into TRS");
        }
        if (const LumaAnimationTrack* track = tracks[index]) {
            translation = Sample(track->translations, sampleTime, translation);
            rotation = Sample(track->rotations, sampleTime, rotation);
            scale = Sample(track->scales, sampleTime, scale);
        }
        localTransforms[index] = Math::ComposeTRS(translation, rotation, scale);
    }
    return true;
}

bool BuildSkeletalSkinMatrices(const LumaSkeletonData& skeleton, const LumaSkinBinding& skin,
                               std::span<const Math::Mat4> localTransforms,
                               std::vector<Math::Mat4>& skinMatrices, std::string* error) {
    if (error != nullptr) error->clear();
    std::string validationError;
    if (!skeleton.IsValid(&validationError)) {
        if (error != nullptr) *error = validationError;
        return false;
    }
    if (skin.skeletonAsset.IsValid() == false ||
        skin.inverseBindMatrices.size() != skeleton.joints.size() ||
        localTransforms.size() != skeleton.joints.size()) {
        return Fail(error, "Skin binding or local pose does not match the skeleton");
    }
    std::vector<Math::Mat4> globalMatrices(skeleton.joints.size());
    skinMatrices.resize(skeleton.joints.size());
    for (usize index = 0; index < skeleton.joints.size(); ++index) {
        const LumaJoint& joint = skeleton.joints[index];
        const Math::Mat4& local = localTransforms[index];
        if (!IsFinite(local) || !IsFinite(skin.inverseBindMatrices[index])) {
            return Fail(error, "Skin pose contains a non-finite transform");
        }
        globalMatrices[index] = joint.parentIndex < 0
                                    ? local
                                    : globalMatrices[static_cast<usize>(joint.parentIndex)] * local;
        skinMatrices[index] = globalMatrices[index] * skin.inverseBindMatrices[index];
        if (!IsFinite(skinMatrices[index])) {
            return Fail(error, "Evaluated skin matrix is not finite");
        }
    }
    return true;
}

namespace {
const LumaAnimationTrack* TrackFor(const LumaAnimationClipData& clip, int joint) {
    for (const LumaAnimationTrack& t : clip.tracks)
        if (static_cast<int>(t.jointIndex) == joint) return &t;
    return nullptr;
}
}  // namespace

Math::Vec3 SampleRootMotionDelta(const LumaSkeletonData& skeleton,
                                 const LumaAnimationClipData& animation, int rootJoint,
                                 f64 fromTime, f64 toTime, bool looping) {
    if (rootJoint < 0 || rootJoint >= static_cast<int>(skeleton.joints.size())) return {};
    const LumaAnimationTrack* track = TrackFor(animation, rootJoint);
    if (track == nullptr || track->translations.empty()) return {};
    const Math::Mat4& bind = skeleton.joints[static_cast<usize>(rootJoint)].localBindTransform;
    const Math::Vec3 bindT{bind.m[12], bind.m[13], bind.m[14]};
    auto at = [&](f64 t) { return Sample(track->translations, t, bindT); };
    const f64 duration = animation.durationSeconds;
    Math::Vec3 delta;
    if (looping && duration > 0.0 && toTime < fromTime) {
        // Wrapped past the loop point: travel to the end, then from the start.
        delta = (at(duration) - at(fromTime)) + (at(toTime) - at(0.0));
    } else {
        delta = at(toTime) - at(fromTime);
    }
    delta.y = 0.0f;  // horizontal travel only; vertical stays in the pose
    return delta;
}

namespace {
// Model-space position of `joint` composed up its parent chain from `locals`.
Math::Vec3 ModelPosition(const LumaSkeletonData& skeleton, std::span<const Math::Mat4> locals,
                         int joint) {
    std::vector<int> chain;  // joint, parent, ... , root
    for (int j = joint; j >= 0 && j < static_cast<int>(locals.size());
         j = skeleton.joints[static_cast<usize>(j)].parentIndex) {
        chain.push_back(j);
    }
    Math::Mat4 model = Math::Mat4::Identity();
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) model = model * locals[static_cast<usize>(*it)];
    return {model.m[12], model.m[13], model.m[14]};
}
}  // namespace

Math::Vec3 SampleRootMotionModelDelta(const LumaSkeletonData& skeleton,
                                      const LumaAnimationClipData& animation, int motionJoint,
                                      f64 fromTime, f64 toTime, bool looping) {
    if (motionJoint < 0 || motionJoint >= static_cast<int>(skeleton.joints.size())) return {};
    auto modelAt = [&](f64 t) -> Math::Vec3 {
        std::vector<Math::Mat4> pose;
        if (!EvaluateSkeletalLocalPose(skeleton, &animation, t, false, pose, nullptr)) return {};
        return ModelPosition(skeleton, pose, motionJoint);
    };
    const f64 duration = animation.durationSeconds;
    Math::Vec3 delta;
    if (looping && duration > 0.0 && toTime < fromTime) {
        // Wrapped past the loop point: travel to the end, then from the start.
        delta = (modelAt(duration) - modelAt(fromTime)) + (modelAt(toTime) - modelAt(0.0));
    } else {
        delta = modelAt(toTime) - modelAt(fromTime);
    }
    delta.y = 0.0f;  // horizontal travel only
    return delta;
}

void PinRootMotionInPlace(const LumaSkeletonData& skeleton, std::span<Math::Mat4> localTransforms,
                          int motionJoint) {
    if (motionJoint < 0 || motionJoint >= static_cast<int>(localTransforms.size()) ||
        motionJoint >= static_cast<int>(skeleton.joints.size())) {
        return;
    }
    // Bind local transforms of the ancestor chain (for the rest position).
    std::vector<Math::Mat4> bindLocals(skeleton.joints.size());
    for (usize i = 0; i < skeleton.joints.size(); ++i) bindLocals[i] = skeleton.joints[i].localBindTransform;

    const Math::Vec3 current = ModelPosition(skeleton, localTransforms, motionJoint);
    const Math::Vec3 rest = ModelPosition(skeleton, bindLocals, motionJoint);

    // Counter the horizontal drift at the chain's root: shifting the root's
    // model-space translation moves the whole skeleton with it.
    int root = motionJoint;
    while (skeleton.joints[static_cast<usize>(root)].parentIndex >= 0)
        root = skeleton.joints[static_cast<usize>(root)].parentIndex;
    Math::Mat4& rootPose = localTransforms[static_cast<usize>(root)];
    rootPose.m[12] -= current.x - rest.x;  // x drift
    rootPose.m[14] -= current.z - rest.z;  // z drift
    // Vertical position, rotation and every other bone are kept.
}

}  // namespace Luma
