#include "Luma/Asset/LumaAnimation.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <unordered_set>

#include "Luma/Core/Log.h"

namespace Luma {
namespace {

constexpr u32 kMaxRecords = 1'000'000;

struct FileHeader {
    char magic[4];
    u32 version;
    u32 flags;
    u32 reserved;
};

static_assert(sizeof(FileHeader) == 16);

bool Fail(std::string* error, const char* message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

bool WriteHeader(std::ofstream& file) {
    const FileHeader header{{'L', 'A', 'N', 'M'}, 1, 0, 0};
    file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    return file.good();
}

bool ReadHeader(std::ifstream& file) {
    FileHeader header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    return file.good() && header.version == 1 && header.flags == 0 &&
           std::equal(std::begin(header.magic), std::end(header.magic), "LANM");
}

bool WriteString(std::ofstream& file, const std::string& value) {
    if (value.size() > std::numeric_limits<u32>::max()) {
        return false;
    }
    const u32 size = static_cast<u32>(value.size());
    file.write(reinterpret_cast<const char*>(&size), sizeof(size));
    if (size > 0) {
        file.write(value.data(), size);
    }
    return file.good();
}

bool ReadString(std::ifstream& file, std::string& value) {
    u32 size = 0;
    file.read(reinterpret_cast<char*>(&size), sizeof(size));
    if (!file.good() || size > 1'048'576) {
        return false;
    }
    value.resize(size);
    if (size > 0) {
        file.read(value.data(), size);
    }
    return file.good();
}

bool ReadCount(std::ifstream& file, u32& count) {
    file.read(reinterpret_cast<char*>(&count), sizeof(count));
    return file.good() && count <= kMaxRecords;
}

bool IsFinite(const Math::Vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool IsFinite(const Math::Quat& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) &&
           std::isfinite(value.w);
}

template <typename Key, typename ValueCheck>
bool ValidateKeys(const std::vector<Key>& keys, f64 duration, ValueCheck valueCheck) {
    f64 previous = -1.0;
    for (const Key& key : keys) {
        if (!std::isfinite(key.timeSeconds) || key.timeSeconds < 0.0 ||
            key.timeSeconds < previous || key.timeSeconds > duration + 1.0e-6 ||
            !valueCheck(key.value)) {
            return false;
        }
        previous = key.timeSeconds;
    }
    return true;
}

bool WriteVectorKeys(std::ofstream& file, const std::vector<LumaAnimationVectorKey>& keys) {
    if (keys.size() > std::numeric_limits<u32>::max()) {
        return false;
    }
    const u32 count = static_cast<u32>(keys.size());
    file.write(reinterpret_cast<const char*>(&count), sizeof(count));
    for (const auto& key : keys) {
        file.write(reinterpret_cast<const char*>(&key.timeSeconds), sizeof(key.timeSeconds));
        file.write(reinterpret_cast<const char*>(&key.value), sizeof(key.value));
    }
    return file.good();
}

bool ReadVectorKeys(std::ifstream& file, std::vector<LumaAnimationVectorKey>& keys) {
    u32 count = 0;
    if (!ReadCount(file, count)) {
        return false;
    }
    keys.resize(count);
    for (auto& key : keys) {
        file.read(reinterpret_cast<char*>(&key.timeSeconds), sizeof(key.timeSeconds));
        file.read(reinterpret_cast<char*>(&key.value), sizeof(key.value));
    }
    return file.good();
}

bool WriteRotationKeys(std::ofstream& file, const std::vector<LumaAnimationRotationKey>& keys) {
    if (keys.size() > std::numeric_limits<u32>::max()) {
        return false;
    }
    const u32 count = static_cast<u32>(keys.size());
    file.write(reinterpret_cast<const char*>(&count), sizeof(count));
    for (const auto& key : keys) {
        file.write(reinterpret_cast<const char*>(&key.timeSeconds), sizeof(key.timeSeconds));
        file.write(reinterpret_cast<const char*>(&key.value), sizeof(key.value));
    }
    return file.good();
}

bool ReadRotationKeys(std::ifstream& file, std::vector<LumaAnimationRotationKey>& keys) {
    u32 count = 0;
    if (!ReadCount(file, count)) {
        return false;
    }
    keys.resize(count);
    for (auto& key : keys) {
        file.read(reinterpret_cast<char*>(&key.timeSeconds), sizeof(key.timeSeconds));
        file.read(reinterpret_cast<char*>(&key.value), sizeof(key.value));
    }
    return file.good();
}

}  // namespace

bool LumaAnimationClipData::IsValid(std::string* error) const {
    if (error != nullptr) {
        error->clear();
    }
    if (version != 1) {
        return Fail(error, "Unsupported animation clip version");
    }
    if (name.empty()) {
        return Fail(error, "Animation clip has no name");
    }
    if (!skeletonAsset.IsValid()) {
        return Fail(error, "Animation clip has no skeleton asset reference");
    }
    if (!std::isfinite(durationSeconds) || durationSeconds < 0.0) {
        return Fail(error, "Animation clip has an invalid duration");
    }
    if (tracks.empty()) {
        return Fail(error, "Animation clip has no joint tracks");
    }

    std::unordered_set<u32> joints;
    for (const LumaAnimationTrack& track : tracks) {
        if (!joints.insert(track.jointIndex).second) {
            return Fail(error, "Animation clip contains duplicate joint tracks");
        }
        if (track.translations.empty() && track.rotations.empty() && track.scales.empty()) {
            return Fail(error, "Animation track has no keys");
        }
        if (!ValidateKeys(track.translations, durationSeconds,
                         [](const Math::Vec3& value) { return IsFinite(value); })) {
            return Fail(error, "Animation translation keys are invalid");
        }
        if (!ValidateKeys(track.scales, durationSeconds,
                         [](const Math::Vec3& value) { return IsFinite(value); })) {
            return Fail(error, "Animation scale keys are invalid");
        }
        if (!ValidateKeys(track.rotations, durationSeconds, [](const Math::Quat& value) {
                if (!IsFinite(value)) {
                    return false;
                }
                const f32 magnitude = Math::Dot(value, value);
                return std::isfinite(magnitude) && std::fabs(magnitude - 1.0f) <= 1.0e-3f;
            })) {
            return Fail(error, "Animation rotation keys are invalid");
        }
    }
    return true;
}

bool LumaAnimationClipData::IsValidForJointCount(usize jointCount, std::string* error) const {
    if (!IsValid(error)) {
        return false;
    }
    for (const LumaAnimationTrack& track : tracks) {
        if (track.jointIndex >= jointCount) {
            return Fail(error, "Animation track references a missing skeleton joint");
        }
    }
    return true;
}

namespace LumaAnimationIO {

bool WriteAnimation(const std::filesystem::path& outputPath, const LumaAnimationClipData& animation) {
    std::string error;
    if (!animation.IsValid(&error) || animation.tracks.size() > std::numeric_limits<u32>::max()) {
        LUMA_LOG_ERROR("LumaAnimationIO", "Invalid animation data for '{}': {}",
                       outputPath.string(), error.empty() ? "too many tracks" : error);
        return false;
    }
    std::ofstream file(outputPath, std::ios::binary);
    if (!file.is_open()) {
        LUMA_LOG_ERROR("LumaAnimationIO", "Failed to open file for writing: {}", outputPath.string());
        return false;
    }
    if (!WriteHeader(file) || !WriteString(file, animation.name)) {
        return false;
    }
    file.write(reinterpret_cast<const char*>(&animation.durationSeconds), sizeof(animation.durationSeconds));
    file.write(reinterpret_cast<const char*>(animation.skeletonAsset.bytes),
               sizeof(animation.skeletonAsset.bytes));
    const u32 trackCount = static_cast<u32>(animation.tracks.size());
    file.write(reinterpret_cast<const char*>(&trackCount), sizeof(trackCount));
    for (const LumaAnimationTrack& track : animation.tracks) {
        file.write(reinterpret_cast<const char*>(&track.jointIndex), sizeof(track.jointIndex));
        if (!WriteVectorKeys(file, track.translations) || !WriteRotationKeys(file, track.rotations) ||
            !WriteVectorKeys(file, track.scales)) {
            return false;
        }
    }
    if (!file.good()) {
        return false;
    }
    LUMA_LOG_INFO("LumaAnimationIO", "Wrote animation to: {} ({} tracks, {:.3f}s)",
                  outputPath.string(), trackCount, animation.durationSeconds);
    return true;
}

std::optional<LumaAnimationClipData> ReadAnimation(const std::filesystem::path& inputPath,
                                                    std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    const auto fail = [&](const char* message) -> std::optional<LumaAnimationClipData> {
        if (error != nullptr) {
            *error = message;
        }
        LUMA_LOG_ERROR("LumaAnimationIO", "Failed to read '{}': {}", inputPath.string(), message);
        return std::nullopt;
    };

    std::ifstream file(inputPath, std::ios::binary);
    if (!file.is_open()) {
        return fail("Could not open file");
    }
    if (!ReadHeader(file)) {
        return fail("Invalid animation file header");
    }
    LumaAnimationClipData animation;
    if (!ReadString(file, animation.name)) {
        return fail("Invalid animation name");
    }
    file.read(reinterpret_cast<char*>(&animation.durationSeconds), sizeof(animation.durationSeconds));
    file.read(reinterpret_cast<char*>(animation.skeletonAsset.bytes), sizeof(animation.skeletonAsset.bytes));
    u32 trackCount = 0;
    if (!file.good() || !ReadCount(file, trackCount)) {
        return fail("Invalid animation header data");
    }
    animation.tracks.resize(trackCount);
    for (LumaAnimationTrack& track : animation.tracks) {
        file.read(reinterpret_cast<char*>(&track.jointIndex), sizeof(track.jointIndex));
        if (!file.good() || !ReadVectorKeys(file, track.translations) ||
            !ReadRotationKeys(file, track.rotations) || !ReadVectorKeys(file, track.scales)) {
            return fail("Truncated animation track data");
        }
    }
    std::string validationError;
    if (!file.good() || !animation.IsValid(&validationError)) {
        return fail(validationError.empty() ? "Truncated animation data" : validationError.c_str());
    }
    return animation;
}

}  // namespace LumaAnimationIO

}  // namespace Luma
