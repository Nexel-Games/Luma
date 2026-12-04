#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/Scene/AnimationSystem.h"

using Catch::Approx;
using namespace Luma;

namespace {

LumaSkeletonData MakeSkeleton() {
    LumaSkeletonData skeleton;
    skeleton.name = "TestSkeleton";
    skeleton.joints = {{"Root", -1, Math::Mat4::Identity()},
                       {"Child", 0, Math::Translate({0.0f, 1.0f, 0.0f})}};
    return skeleton;
}

LumaSkinBinding MakeSkin(const LumaSkeletonData& skeleton) {
    LumaSkinBinding skin;
    skin.skeletonAsset = MakeAssetIdFromKey("test-skeleton");
    skin.inverseBindMatrices.resize(skeleton.joints.size(), Math::Mat4::Identity());
    return skin;
}

LumaAnimationClipData MakeAnimation(const AssetId& skeleton) {
    LumaAnimationClipData animation;
    animation.name = "MoveRoot";
    animation.durationSeconds = 1.0;
    animation.skeletonAsset = skeleton;
    LumaAnimationTrack root;
    root.jointIndex = 0;
    root.translations = {{0.0, {0.0f, 0.0f, 0.0f}}, {1.0, {2.0f, 0.0f, 0.0f}}};
    animation.tracks.push_back(root);
    return animation;
}

}  // namespace

TEST_CASE("Animation evaluation samples channels and composes the joint hierarchy",
          "[scene][animation]") {
    const LumaSkeletonData skeleton = MakeSkeleton();
    const LumaSkinBinding skin = MakeSkin(skeleton);
    const LumaAnimationClipData animation = MakeAnimation(skin.skeletonAsset);
    std::vector<Math::Mat4> matrices;
    std::string error;

    REQUIRE(EvaluateSkeletalPose(skeleton, skin, animation, 0.25, false, matrices, &error));
    REQUIRE(matrices.size() == 2);
    CHECK(matrices[0].m[12] == Approx(0.5f));
    CHECK(matrices[1].m[12] == Approx(0.5f));
    CHECK(matrices[1].m[13] == Approx(1.0f));
}

TEST_CASE("Animation evaluation wraps looping time and rejects mismatched skeletons",
          "[scene][animation]") {
    const LumaSkeletonData skeleton = MakeSkeleton();
    const LumaSkinBinding skin = MakeSkin(skeleton);
    const LumaAnimationClipData animation = MakeAnimation(skin.skeletonAsset);
    std::vector<Math::Mat4> matrices;
    std::string error;

    REQUIRE(EvaluateSkeletalPose(skeleton, skin, animation, 1.25, true, matrices, &error));
    CHECK(matrices[0].m[12] == Approx(0.5f));

    LumaAnimationClipData mismatched = animation;
    mismatched.skeletonAsset = MakeAssetIdFromKey("another-skeleton");
    CHECK_FALSE(EvaluateSkeletalPose(skeleton, skin, mismatched, 0.0, false, matrices, &error));
    CHECK(error == "Animation and skin binding do not reference the same skeleton");
}

TEST_CASE("Root motion: travel can be stripped from the pose and sampled as a delta",
          "[animation][rootmotion]") {
    const LumaSkeletonData skeleton = MakeSkeleton();
    const LumaAnimationClipData anim = MakeAnimation(MakeAssetIdFromKey("s"));  // root moves X 0 -> 2

    SECTION("PinRootMotionInPlace returns the pinned joint to its rest position") {
        std::vector<Math::Mat4> pose;
        REQUIRE(EvaluateSkeletalLocalPose(skeleton, &anim, 0.5, false, pose));
        REQUIRE(pose.size() == 2);
        CHECK(pose[0].m[12] == Approx(1.0f));  // halfway: X = 1
        PinRootMotionInPlace(skeleton, pose, 0);
        CHECK(pose[0].m[12] == Approx(0.0f));  // back to bind X
        CHECK(pose[0].m[14] == Approx(0.0f));  // bind Z
        CHECK(pose[1].m[13] == Approx(1.0f));  // child untouched
    }

    SECTION("Pinning the hips cancels travel carried by a parent bone") {
        // The clip moves the root; pinning the child (hips) must still cancel it
        // by countering at the chain root -- this is the real locomotion case.
        std::vector<Math::Mat4> pose;
        REQUIRE(EvaluateSkeletalLocalPose(skeleton, &anim, 0.5, false, pose));
        const Math::Mat4 before = pose[0] * pose[1];
        CHECK(before.m[12] == Approx(1.0f));  // child inherits the root's travel
        PinRootMotionInPlace(skeleton, pose, 1);
        const Math::Mat4 after = pose[0] * pose[1];
        CHECK(after.m[12] == Approx(0.0f));  // child now over its rest position
        CHECK(after.m[13] == Approx(1.0f));  // height kept
    }

    SECTION("SampleRootMotionDelta returns horizontal travel between two times") {
        const Math::Vec3 half = SampleRootMotionDelta(skeleton, anim, 0, 0.0, 0.5, false);
        CHECK(half.x == Approx(1.0f));
        CHECK(half.y == Approx(0.0f));
        CHECK(half.z == Approx(0.0f));
        CHECK(SampleRootMotionDelta(skeleton, anim, 0, 0.0, 1.0, false).x == Approx(2.0f));
        // Looping wrap (0.75 -> 0.25) crosses the loop point: ~half a clip of travel.
        CHECK(SampleRootMotionDelta(skeleton, anim, 0, 0.75, 0.25, true).x == Approx(1.0f));
        // An out-of-range / untracked joint yields no motion.
        CHECK(SampleRootMotionDelta(skeleton, anim, 9, 0.0, 1.0, false).x == Approx(0.0f));
    }

    SECTION("SampleRootMotionModelDelta captures travel carried through the chain") {
        // The child (joint 1) has no translation track of its own, yet its
        // model position inherits the root's travel. The own-track delta misses
        // this; the model delta must not (this is the Drive sampling path).
        CHECK(SampleRootMotionDelta(skeleton, anim, 1, 0.0, 0.5, false).x == Approx(0.0f));
        const Math::Vec3 half = SampleRootMotionModelDelta(skeleton, anim, 1, 0.0, 0.5, false);
        CHECK(half.x == Approx(1.0f));
        CHECK(half.y == Approx(0.0f));  // vertical travel is dropped
        CHECK(half.z == Approx(0.0f));
        CHECK(SampleRootMotionModelDelta(skeleton, anim, 1, 0.0, 1.0, false).x == Approx(2.0f));
        // Looping wrap (0.75 -> 0.25) crosses the loop point: ~half a clip.
        CHECK(SampleRootMotionModelDelta(skeleton, anim, 1, 0.75, 0.25, true).x == Approx(1.0f));
        // An out-of-range joint yields no motion.
        CHECK(SampleRootMotionModelDelta(skeleton, anim, 9, 0.0, 1.0, false).x == Approx(0.0f));
    }
}
