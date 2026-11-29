#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Luma/Asset/AssetId.h"
#include "Luma/Math/Quat.h"

namespace Luma {

struct LumaAnimationVectorKey {
    f64 timeSeconds = 0.0;
    Math::Vec3 value;
};

struct LumaAnimationRotationKey {
    f64 timeSeconds = 0.0;
    Math::Quat value;
};

struct LumaAnimationTrack {
    u32 jointIndex = 0;
    std::vector<LumaAnimationVectorKey> translations;
    std::vector<LumaAnimationRotationKey> rotations;
    std::vector<LumaAnimationVectorKey> scales;
};

struct LumaAnimationClipData {
    u32 version = 1;
    std::string name;
    f64 durationSeconds = 0.0;
    AssetId skeletonAsset;
    std::vector<LumaAnimationTrack> tracks;

    bool IsValid(std::string* error = nullptr) const;
    bool IsValidForJointCount(usize jointCount, std::string* error = nullptr) const;
};

namespace LumaAnimationIO {
bool WriteAnimation(const std::filesystem::path& outputPath, const LumaAnimationClipData& animation);
std::optional<LumaAnimationClipData> ReadAnimation(const std::filesystem::path& inputPath,
                                                    std::string* error = nullptr);
}  // namespace LumaAnimationIO

}  // namespace Luma
