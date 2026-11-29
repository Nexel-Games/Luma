// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "Luma/Rig/Retarget.h"

#include <unordered_map>

namespace Luma::Rig {

bool RetargetClipThroughRig(const LumaSkeletonData& targetSkeleton,
                            std::span<const BoneMappingSlot> sourceSlots,
                            std::span<const BoneMappingSlot> targetSlots,
                            const LumaAnimationClipData& clip, LumaAnimationClipData& out,
                            std::string* error) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };

    // source joint -> slot key, and slot key -> target joint.
    std::unordered_map<int, std::string> sourceJointToSlot;
    for (const BoneMappingSlot& s : sourceSlots) {
        if (s.jointIndex >= 0) sourceJointToSlot[s.jointIndex] = s.key;
    }
    std::unordered_map<std::string, int> slotToTargetJoint;
    const int targetJointCount = static_cast<int>(targetSkeleton.joints.size());
    for (const BoneMappingSlot& s : targetSlots) {
        if (s.jointIndex >= 0 && s.jointIndex < targetJointCount) slotToTargetJoint[s.key] = s.jointIndex;
    }
    if (sourceJointToSlot.empty() || slotToTargetJoint.empty()) {
        return fail("The clip or the character has no mapped bones to retarget through.");
    }

    out = LumaAnimationClipData{};
    out.version = clip.version;
    out.name = clip.name.empty() ? std::string("Retargeted") : clip.name + " (retargeted)";
    out.durationSeconds = clip.durationSeconds;
    out.skeletonAsset = targetSkeleton.joints.empty() ? AssetId{} : clip.skeletonAsset;

    for (const LumaAnimationTrack& track : clip.tracks) {
        const auto slotIt = sourceJointToSlot.find(static_cast<int>(track.jointIndex));
        if (slotIt == sourceJointToSlot.end()) continue;  // unmapped source bone
        const auto targetIt = slotToTargetJoint.find(slotIt->second);
        if (targetIt == slotToTargetJoint.end()) continue;  // slot not on the target

        const bool isRoot = slotIt->second == "root" || slotIt->second == "pelvis";
        LumaAnimationTrack re;
        re.jointIndex = static_cast<u32>(targetIt->second);
        re.rotations = track.rotations;
        re.scales = track.scales;
        // Translation only for the root/pelvis: other bones take the target's
        // own bind translation so limb lengths stay the target's.
        if (isRoot) re.translations = track.translations;
        out.tracks.push_back(std::move(re));
    }

    if (out.tracks.empty()) return fail("The clip and the character share no mapped bones.");
    return true;
}

}  // namespace Luma::Rig
