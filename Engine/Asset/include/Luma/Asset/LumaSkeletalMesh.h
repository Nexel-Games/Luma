#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Luma/Asset/AssetId.h"
#include "Luma/Asset/LumaMesh.h"

namespace Luma {

struct LumaJoint {
    std::string name;
    i32 parentIndex = -1;
    Math::Mat4 localBindTransform = Math::Mat4::Identity();
};

struct LumaSkeletonData {
    u32 version = 1;
    std::string name;
    std::vector<LumaJoint> joints;

    bool IsValid(std::string* error = nullptr) const;
};

struct LumaVertexInfluenceRange {
    u32 offset = 0;
    u32 count = 0;
};

struct LumaBoneInfluence {
    u32 jointIndex = 0;
    f32 weight = 0.0f;
};

struct LumaSkinBinding {
    AssetId skeletonAsset;
    std::vector<Math::Mat4> inverseBindMatrices;
    std::vector<LumaVertexInfluenceRange> vertexInfluenceRanges;
    std::vector<LumaBoneInfluence> influences;

    bool IsValid(const LumaSkeletonData& skeleton, const LumaMeshData& mesh,
                 std::string* error = nullptr) const;
};

struct LumaSkinnedMeshData {
    u32 version = 1;
    LumaMeshData mesh;
    LumaSkinBinding skin;

    bool IsValid(const LumaSkeletonData& skeleton, std::string* error = nullptr) const;
};

namespace LumaSkeletonIO {
bool WriteSkeleton(const std::filesystem::path& outputPath, const LumaSkeletonData& skeleton);
std::optional<LumaSkeletonData> ReadSkeleton(const std::filesystem::path& inputPath);
}  // namespace LumaSkeletonIO

namespace LumaSkinnedMeshIO {
bool WriteSkinnedMesh(const std::filesystem::path& outputPath, const LumaSkinnedMeshData& mesh,
                      const LumaSkeletonData& skeleton);
std::optional<LumaSkinnedMeshData> ReadSkinnedMesh(const std::filesystem::path& inputPath,
                                                   std::string* error = nullptr);
std::optional<LumaSkinnedMeshData> ReadSkinnedMesh(const std::filesystem::path& inputPath,
                                                   const LumaSkeletonData& skeleton,
                                                   std::string* error = nullptr);
}  // namespace LumaSkinnedMeshIO

}  // namespace Luma
