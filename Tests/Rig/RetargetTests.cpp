// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Math/Transform.h"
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

    LumaSkeletonData source;
    source.name = "Source";
    source.joints = {Joint("Hips", -1),      Joint("LeftArm", 0),  Joint("RightArm", 0),
                     Joint("Spine", 0),      Joint("Head", 3),     Joint("LeftLeg", 0),
                     Joint("RightLeg", 0),   Joint("Extra", 0)};  // index 7 exists but is unmapped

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
    REQUIRE(RetargetClipThroughRig(source, target, sourceSlots, targetSlots, clip, out, &error));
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

namespace {

LumaJoint PosedJoint(const char* name, int parent, const Math::Vec3& t, f32 scale = 1.0f) {
    LumaJoint j = Joint(name, parent);
    j.localBindTransform = Math::ComposeTRS(t, Math::Quat::Identity(), Math::Vec3{scale, scale, scale});
    return j;
}

// Model-space joint positions of `skeleton` posed by `clip` at time 0 (rotation
// and translation keys only; untracked joints keep their bind).
std::vector<Math::Vec3> PosedPositions(const LumaSkeletonData& skeleton, const LumaAnimationClipData& clip) {
    std::vector<Math::Mat4> global(skeleton.joints.size());
    for (usize i = 0; i < skeleton.joints.size(); ++i) {
        Math::Vec3 t, s;
        Math::Quat r;
        REQUIRE(Math::DecomposeTRS(skeleton.joints[i].localBindTransform, t, r, s));
        if (const LumaAnimationTrack* track = FindTrack(clip, static_cast<u32>(i))) {
            if (!track->rotations.empty()) r = track->rotations.front().value;
            if (!track->translations.empty()) t = track->translations.front().value;
        }
        const Math::Mat4 local = Math::ComposeTRS(t, r, s);
        const int parent = skeleton.joints[i].parentIndex;
        global[i] = parent >= 0 ? global[static_cast<usize>(parent)] * local : local;
    }
    std::vector<Math::Vec3> positions;
    for (const Math::Mat4& m : global) positions.push_back({m.m[12], m.m[13], m.m[14]});
    return positions;
}

LumaAnimationTrack BindTrack(u32 joint) {
    LumaAnimationTrack t;
    t.jointIndex = joint;
    t.rotations.push_back({0.0, Math::Quat::Identity()});
    return t;
}

}  // namespace

TEST_CASE("Retargeting re-aims an A-pose character to a T-pose clip", "[rig][retarget]") {
    // Source rests in a T-pose (arm straight out along +X); the target rests in
    // an A-pose (arm angled down 45 degrees). Playing the source's rest pose must
    // put the target's arm out along +X too, not fold it further down.
    LumaSkeletonData source;
    source.joints = {PosedJoint("Hips", -1, {0, 1, 0}), PosedJoint("LeftArm", 0, {0.2f, 0.5f, 0}),
                     PosedJoint("LeftForeArm", 1, {0.3f, 0, 0}), PosedJoint("LeftHand", 2, {0.25f, 0, 0})};
    LumaSkeletonData target;
    target.joints = {PosedJoint("pelvis", -1, {0, 1, 0}), PosedJoint("upperarm_l", 0, {0.2f, 0.5f, 0}),
                     PosedJoint("lowerarm_l", 1, {0.2f, -0.2f, 0}), PosedJoint("hand_l", 2, {0.2f, -0.2f, 0})};
    const std::vector<BoneMappingSlot> slots = {Slot("pelvis", 0), Slot("left_upper_arm", 1),
                                                Slot("left_lower_arm", 2), Slot("left_hand", 3)};

    LumaAnimationClipData clip;
    clip.durationSeconds = 1.0;
    clip.tracks = {BindTrack(0), BindTrack(1), BindTrack(2), BindTrack(3)};

    LumaAnimationClipData out;
    std::string error;
    REQUIRE(RetargetClipThroughRig(source, target, slots, slots, clip, out, &error));
    const std::vector<Math::Vec3> p = PosedPositions(target, out);
    const Math::Vec3 upper = p[2] - p[1];
    const Math::Vec3 lower = p[3] - p[2];
    CHECK(upper.x > 0.28f);  // |upper| = 0.2828, now horizontal
    CHECK(std::abs(upper.y) < 1e-3f);
    CHECK(lower.x > 0.28f);
    CHECK(std::abs(lower.y) < 1e-3f);
}

TEST_CASE("Retargeted hips motion honours armature scale and stays grounded", "[rig][retarget]") {
    // Mixamo-style source: an armature scaled 0.01 with hips 100 units up
    // (1 m in model space). The hips drop 10 units (0.1 m) over the clip.
    LumaSkeletonData source;
    source.joints = {PosedJoint("Armature", -1, {0, 0, 0}, 0.01f), PosedJoint("Hips", 0, {0, 100, 0})};
    LumaSkeletonData target;
    target.joints = {PosedJoint("pelvis", -1, {0, 1, 0})};
    const std::vector<BoneMappingSlot> sourceSlots = {Slot("pelvis", 1)};
    const std::vector<BoneMappingSlot> targetSlots = {Slot("pelvis", 0)};

    LumaAnimationClipData clip;
    clip.durationSeconds = 1.0;
    LumaAnimationTrack hips = BindTrack(1);
    hips.translations.push_back({0.0, Math::Vec3{0, 100, 0}});
    hips.translations.push_back({1.0, Math::Vec3{0, 90, 0}});
    clip.tracks = {hips};

    LumaAnimationClipData out;
    std::string error;
    REQUIRE(RetargetClipThroughRig(source, target, sourceSlots, targetSlots, clip, out, &error));
    const LumaAnimationTrack* pelvis = FindTrack(out, 0);
    REQUIRE(pelvis != nullptr);
    REQUIRE(pelvis->translations.size() == 2);
    CHECK(std::abs(pelvis->translations.front().value.y - 1.0f) < 1e-4f);
    CHECK(std::abs(pelvis->translations.back().value.y - 0.9f) < 1e-4f);
}

TEST_CASE("Retargeting fails when nothing maps", "[rig][retarget]") {
    LumaSkeletonData target;
    target.joints = {Joint("Root", -1)};
    LumaSkeletonData sourceSkeleton;
    sourceSkeleton.joints = {Joint("Root", -1), Joint("A", 0), Joint("B", 0), Joint("Hand", 0)};
    const std::vector<BoneMappingSlot> source = {Slot("left_hand", 3)};
    const std::vector<BoneMappingSlot> targetSlots = {Slot("pelvis", 0)};  // disjoint slots
    LumaAnimationClipData clip;
    clip.tracks = {Track(3, false)};
    LumaAnimationClipData out;
    std::string error;
    CHECK_FALSE(RetargetClipThroughRig(sourceSkeleton, target, source, targetSlots, clip, out, &error));
    CHECK_FALSE(error.empty());
}
