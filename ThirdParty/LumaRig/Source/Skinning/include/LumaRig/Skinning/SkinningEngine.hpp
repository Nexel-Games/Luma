// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Assets/CharacterDocument.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"
#include "LumaRig/Skinning/SkinningTypes.hpp"

#include <cstddef>
#include <vector>

namespace lrb::skinning
{

class SkinningEngine
{
public:
    static std::vector<math::Mat4> ComputeSkinningMatrices(const skeleton::WorkingSkeleton& skeleton);

    /// Evaluates Linear Blend Skinning (LBS) into `outVertices`.
    static void EvaluateLinearBlendSkinning(
        const assets::MeshData& bindMesh,
        const std::vector<assets::VertexSkinInfluence>& influences,
        const std::vector<math::Mat4>& skinMatrices,
        std::vector<assets::Vertex>& outVertices);

    /// Generates automatic proximity-based skin weights from bone segments.
    static void GenerateAutomaticWeights(
        const assets::MeshData& bindMesh,
        const skeleton::WorkingSkeleton& skeleton,
        std::vector<assets::VertexSkinInfluence>& outInfluences,
        std::size_t maxInfluences = assets::kMaxVertexInfluences,
        float falloffPower = 2.0f);

    static void NormalizeWeights(
        std::vector<assets::VertexSkinInfluence>& influences,
        std::size_t maxInfluences = assets::kMaxVertexInfluences);

    static void SmoothWeights(
        const assets::MeshData& bindMesh,
        std::vector<assets::VertexSkinInfluence>& influences,
        float factor = 0.5f);

    static std::size_t MirrorWeightsX(
        const assets::MeshData& bindMesh,
        const skeleton::WorkingSkeleton& skeleton,
        std::vector<assets::VertexSkinInfluence>& influences);

    [[nodiscard]] static SkinWeightStats InspectWeights(
        const std::vector<assets::VertexSkinInfluence>& influences,
        std::size_t boneCount);

    [[nodiscard]] static std::vector<float> ExtractBoneWeightHeatmap(
        const std::vector<assets::VertexSkinInfluence>& influences,
        std::size_t boneIndex);
};

} // namespace lrb::skinning
