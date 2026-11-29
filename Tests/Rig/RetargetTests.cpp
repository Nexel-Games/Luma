// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Rig/Retarget.h"

using namespace Luma;
using namespace Luma::Rig;

namespace {

BoneMappingSlot Slot(const char* key, int joint) {
    BoneMappingSlot s;
    s.key = key;
    s.jointIndex = joint;
    return s;
}

LumaJoint Joint(const char* name, int parent) {
    LumaJoint j;
    j.name = name;
    j.parentIndex = parent;
    return j;
}

LumaAnimationTrack Track(u32 joint, bool withTranslation) {
    LumaAnimationTrack t;
    t.jointIndex = joint;
    t.rotations.push_back({0.0, Math::Quat{1, 0, 0, 0}});
    t.rotations.push_back({1.0, Math::Quat{0, 1, 0, 0}});
    if (withTranslation) t.translations.push_back({0.0, Math::Vec3{0, 1, 0}});
    return t;
}

const LumaAnimationTrack* FindTrack(const LumaAnimationClipData& clip, u32 joint) {
    for (const LumaAnimationTrack& t : clip.tracks)
        if (t.jointIndex == joint) return &t;
    return nullptr;
}

}  // namespace

TEST_CASE("Retargeting routes tracks through shared rig slots", "[rig][retarget]") {
    // Source: a Mixamo-style skeleton. Target: differently named bones + an extra.
    LumaSkeletonData target;
    target.name = "Target";
    target.joints = {Joint("Root", -1), Joint("ArmL", 0), Joint("ArmR", 0), Joint("Tail", 0)};

    const std::vector<BoneMappingSlot> sourceSlots = {Slot("pelvis", 0), Slot("left_upper_arm", 1),
                                                      Slot("right_upper_arm", 2)};
    const std::vector<BoneMappingSlot> targetSlots = {Slot("pelvis", 0), Slot("left_upper_arm", 1),
                                                      Slot("right_upper_arm", 2)};

    LumaAnimationClipData clip;
    clip.name = "Walk";
    clip.durationSeconds = 1.0;
    clip.tracks = {
        Track(0, /*withTranslation=*/true),   // pelvis (source joint 0)
        Track(1, /*withTranslation=*/true),   // left upper arm (source joint 1)
        Track(2, /*withTranslation=*/false),  // right upper arm (source joint 2)
        Track(7, /*withTranslation=*/true),   // an unmapped source bone -> dropped
    };

    LumaAnimationClipData out;
    std::string error;
    REQUIRE(RetargetClipThroughRig(target, sourceSlots, targetSlots, clip, out, &error));
    CHECK(out.durationSeconds == 1.0);
    // Three mapped tracks survive; the unmapped one is dropped.
    REQUIRE(out.tracks.size() == 3);
    CHECK(FindTrack(out, 7) == nullptr);

    // pelvis -> target joint 0, keeps translation.
    const LumaAnimationTrack* pelvis = FindTrack(out, 0);
    REQUIRE(pelvis != nullptr);
    CHECK(pelvis->rotations.size() == 2);
    CHECK_FALSE(pelvis->translations.empty());

    // left_upper_arm -> target joint 1, rotation only (translation dropped).
    const LumaAnimationTrack* arm = FindTrack(out, 1);
    REQUIRE(arm != nullptr);
    CHECK(arm->rotations.size() == 2);
    CHECK(arm->translations.empty());
}

TEST_CASE("Retargeting fails when nothing maps", "[rig][retarget]") {
    LumaSkeletonData target;
    target.joints = {Joint("Root", -1)};
    const std::vector<BoneMappingSlot> source = {Slot("left_hand", 3)};
    const std::vector<BoneMappingSlot> targetSlots = {Slot("pelvis", 0)};  // disjoint slots
    LumaAnimationClipData clip;
    clip.tracks = {Track(3, false)};
    LumaAnimationClipData out;
    std::string error;
    CHECK_FALSE(RetargetClipThroughRig(target, source, targetSlots, clip, out, &error));
    CHECK_FALSE(error.empty());
}
