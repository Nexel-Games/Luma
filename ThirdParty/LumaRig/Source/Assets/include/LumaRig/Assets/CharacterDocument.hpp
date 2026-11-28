// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Math/MathTypes.hpp"
#include "LumaRig/Math/Transform.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace lrb::assets
{

inline constexpr std::uint32_t kInvalidBoneIndex = 0xFFFFFFFFu;
inline constexpr std::size_t kMaxVertexInfluences = 4;

struct Vertex
{
    math::Vec3 position{0.0f};
    math::Vec3 normal{0.0f, 1.0f, 0.0f};
    math::Vec3 tangent{1.0f, 0.0f, 0.0f};
    math::Vec2 texCoord{0.0f};
};

struct VertexSkinInfluence
{
    std::array<std::uint32_t, kMaxVertexInfluences> boneIndices{0, 0, 0, 0};
    std::array<float, kMaxVertexInfluences> weights{0.0f, 0.0f, 0.0f, 0.0f};
};

struct MorphTargetSummary
{
    std::string name;
    std::uint32_t vertexCount = 0;
};

struct MeshData
{
    std::string name;
    std::uint32_t materialIndex = 0;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<VertexSkinInfluence> skinInfluences;
    std::vector<MorphTargetSummary> morphTargets;
    bool hasNormals = false;
    bool hasTangents = false;
    bool hasTexCoords = false;
    bool hasSkinWeights = false;
};

struct MaterialData
{
    std::string name;
    math::Vec4 baseColorFactor{0.72f, 0.74f, 0.78f, 1.0f};
    float metallicFactor = 0.0f;
    float roughnessFactor = 0.65f;
    std::string diffuseTexturePath;
    std::string normalTexturePath;
};

struct BoneData
{
    std::uint32_t index = 0;
    std::uint32_t parentIndex = kInvalidBoneIndex;
    std::string name;
    math::Transform localBindTransform;
    math::Mat4 globalBindMatrix{1.0f};
    math::Mat4 inverseBindMatrix{1.0f};
    std::vector<std::uint32_t> children;
};

struct SkeletonData
{
    std::vector<BoneData> bones;
    std::vector<std::uint32_t> rootIndices;

    [[nodiscard]] bool IsEmpty() const noexcept { return bones.empty(); }
    [[nodiscard]] std::uint32_t FindBoneIndex(const std::string& name) const noexcept;
};

struct VectorKey
{
    double timeTicks = 0.0;
    math::Vec3 value{0.0f};
};

struct QuatKey
{
    double timeTicks = 0.0;
    math::Quat value{1.0f, 0.0f, 0.0f, 0.0f};
};

struct BoneAnimationChannel
{
    std::string boneName;
    std::uint32_t boneIndex = kInvalidBoneIndex;
    std::vector<VectorKey> positionKeys;
    std::vector<QuatKey> rotationKeys;
    std::vector<VectorKey> scaleKeys;
};

struct AnimationClipData
{
    std::string name;
    double durationTicks = 0.0;
    double ticksPerSecond = 24.0;
    std::vector<BoneAnimationChannel> channels;

    [[nodiscard]] double GetDurationSeconds() const noexcept
    {
        return ticksPerSecond > 0.0 ? (durationTicks / ticksPerSecond) : 0.0;
    }
};

struct BoundingBox
{
    math::Vec3 min{0.0f};
    math::Vec3 max{0.0f};
    bool valid = false;

    [[nodiscard]] math::Vec3 Center() const noexcept { return (min + max) * 0.5f; }
    [[nodiscard]] float Radius() const noexcept { return valid ? glm::length(max - min) * 0.5f : 1.0f; }
};

/// Immutable/preserved imported character asset document.
struct CharacterDocument
{
    std::filesystem::path sourcePath;
    std::string name;
    std::string sourceFormat;

    std::vector<MeshData> meshes;
    std::vector<MaterialData> materials;
    SkeletonData skeleton;
    std::vector<AnimationClipData> animations;
    BoundingBox bounds;

    [[nodiscard]] std::size_t GetTotalVertexCount() const noexcept;
    [[nodiscard]] std::size_t GetTotalTriangleCount() const noexcept;
    void RecomputeBounds() noexcept;
};

} // namespace lrb::assets
