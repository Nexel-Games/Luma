#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

#include "Luma/Asset/LumaAnimation.h"

using Catch::Approx;
using namespace Luma;

namespace {

LumaAnimationClipData MakeAnimation() {
    LumaAnimationClipData animation;
    animation.name = "Walk";
    animation.durationSeconds = 1.0;
    animation.skeletonAsset = MakeAssetIdFromKey("animation-skeleton");
    LumaAnimationTrack root;
    root.jointIndex = 0;
    root.translations = {{0.0, {0.0f, 0.0f, 0.0f}}, {1.0, {1.0f, 0.0f, 0.0f}}};
    root.rotations = {{0.0, Math::Quat::Identity()}, {1.0, Math::Quat::Identity()}};
    animation.tracks.push_back(root);
    return animation;
}

}  // namespace

TEST_CASE("Animation clip files round-trip key streams and skeleton references",
          "[asset][animation][serialization]") {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "luma-animation-io-roundtrip";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    const std::filesystem::path file = folder / "Walk.lanim";
    const LumaAnimationClipData source = MakeAnimation();

    REQUIRE(source.IsValid());
    REQUIRE(LumaAnimationIO::WriteAnimation(file, source));
    std::string error;
    const auto loaded = LumaAnimationIO::ReadAnimation(file, &error);
    INFO(error);
    REQUIRE(loaded);
    CHECK(loaded->name == source.name);
    CHECK(loaded->durationSeconds == Approx(source.durationSeconds));
    CHECK(loaded->skeletonAsset == source.skeletonAsset);
    REQUIRE(loaded->tracks.size() == 1);
    REQUIRE(loaded->tracks[0].translations.size() == 2);
    CHECK(loaded->tracks[0].translations[1].value.x == Approx(1.0f));
    CHECK(loaded->tracks[0].rotations.size() == 2);

    std::filesystem::remove_all(folder);
}

TEST_CASE("Animation clips reject invalid time ordering and joint bindings", "[asset][animation]") {
    LumaAnimationClipData animation = MakeAnimation();
    animation.tracks[0].translations[1].timeSeconds = -0.5;
    std::string error;
    CHECK_FALSE(animation.IsValid(&error));
    CHECK_FALSE(error.empty());

    animation = MakeAnimation();
    CHECK_FALSE(animation.IsValidForJointCount(0, &error));
    CHECK(error == "Animation track references a missing skeleton joint");
}
