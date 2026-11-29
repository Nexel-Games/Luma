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
