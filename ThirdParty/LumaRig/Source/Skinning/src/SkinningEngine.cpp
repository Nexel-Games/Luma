// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Skinning/SkinningEngine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

namespace lrb::skinning
{
namespace
{

float DistancePointToSegment(const math::Vec3& p, const math::Vec3& a, const math::Vec3& b) noexcept
{
    const math::Vec3 ab = b - a;
    const float lenSq = glm::dot(ab, ab);
    if (lenSq < 1e-8f)
    {
        return glm::length(p - a);
    }
    const float t = math::Clamp(glm::dot(p - a, ab) / lenSq, 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

} // namespace

std::vector<math::Mat4> SkinningEngine::ComputeSkinningMatrices(const skeleton::WorkingSkeleton& skeleton)
{
    const auto& bones = skeleton.GetBones();
    std::vector<math::Mat4> matrices;
    matrices.reserve(bones.size());
    for (const auto& bone : bones)
    {
        matrices.push_back(bone.globalPoseMatrix * bone.inverseBindMatrix);
    }
    return matrices;
}

void SkinningEngine::EvaluateLinearBlendSkinning(
    const assets::MeshData& bindMesh,
    const std::vector<assets::VertexSkinInfluence>& influences,
    const std::vector<math::Mat4>& skinMatrices,
    std::vector<assets::Vertex>& outVertices)
{
    outVertices = bindMesh.vertices;
    if (influences.size() != bindMesh.vertices.size() || skinMatrices.empty())
    {
        return;
    }

    for (std::size_t vIdx = 0; vIdx < bindMesh.vertices.size(); ++vIdx)
    {
        const auto& src = bindMesh.vertices[vIdx];
        const auto& inf = influences[vIdx];

        math::Mat4 blendMat(0.0f);
        float weightSum = 0.0f;
        for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
        {
            const float w = inf.weights[k];
            const std::uint32_t bIdx = inf.boneIndices[k];
            if (w > 0.0f && bIdx < skinMatrices.size())
            {
                blendMat += w * skinMatrices[bIdx];
                weightSum += w;
            }
        }

        if (weightSum <= 1e-6f)
        {
            continue;
        }

        if (std::abs(weightSum - 1.0f) > 1e-4f)
        {
            blendMat /= weightSum;
        }

        auto& dst = outVertices[vIdx];
        dst.position = math::Vec3(blendMat * math::Vec4(src.position, 1.0f));
        const math::Vec3 n = math::Mat3(blendMat) * src.normal;
        const float nLen = glm::length(n);
        dst.normal = nLen > 1e-5f ? (n / nLen) : math::Vec3(0.0f, 1.0f, 0.0f);
    }
}

void SkinningEngine::GenerateAutomaticWeights(
    const assets::MeshData& bindMesh,
    const skeleton::WorkingSkeleton& skeleton,
    std::vector<assets::VertexSkinInfluence>& outInfluences,
    std::size_t maxInfluences,
    float falloffPower)
{
    outInfluences.assign(bindMesh.vertices.size(), assets::VertexSkinInfluence{});
    const auto& bones = skeleton.GetBones();
    if (bones.empty() || bindMesh.vertices.empty())
    {
        return;
    }

    const std::size_t kLimit = std::min(maxInfluences, assets::kMaxVertexInfluences);
    const float power = std::max(falloffPower, 0.5f);

    // Precompute bone segments in bind space
    struct BoneSegment
    {
        std::uint32_t boneIndex = 0;
        math::Vec3 a{0.0f};
        math::Vec3 b{0.0f};
    };
    std::vector<BoneSegment> segments;
    segments.reserve(bones.size());

    for (std::size_t i = 0; i < bones.size(); ++i)
    {
        const math::Vec3 pos(bones[i].globalBindMatrix[3]);
        math::Vec3 endPos = pos;
        const auto children = skeleton.GetChildBoneIds(bones[i].id);
        if (!children.empty())
        {
            if (const auto* child = skeleton.FindBone(children[0]))
            {
                endPos = math::Vec3(child->globalBindMatrix[3]);
            }
        }
        segments.push_back(BoneSegment{static_cast<std::uint32_t>(i), pos, endPos});
    }

    std::vector<std::pair<float, std::uint32_t>> scored;
    scored.reserve(segments.size());

    for (std::size_t vIdx = 0; vIdx < bindMesh.vertices.size(); ++vIdx)
    {
        const math::Vec3& vPos = bindMesh.vertices[vIdx].position;
        scored.clear();
        for (const auto& seg : segments)
        {
            const float dist = DistancePointToSegment(vPos, seg.a, seg.b);
            const float w = 1.0f / std::pow(dist + 0.02f, power);
            scored.emplace_back(w, seg.boneIndex);
        }

        std::partial_sort(
            scored.begin(),
            scored.begin() + static_cast<std::ptrdiff_t>(std::min(kLimit, scored.size())),
            scored.end(),
            [](const auto& lhs, const auto& rhs) { return lhs.first > rhs.first; });

        auto& inf = outInfluences[vIdx];
        const std::size_t count = std::min(kLimit, scored.size());
        for (std::size_t k = 0; k < count; ++k)
        {
            inf.boneIndices[k] = scored[k].second;
            inf.weights[k] = scored[k].first;
        }
    }

    NormalizeWeights(outInfluences, kLimit);
}

void SkinningEngine::NormalizeWeights(
    std::vector<assets::VertexSkinInfluence>& influences,
    std::size_t maxInfluences)
{
    const std::size_t kLimit = std::min(maxInfluences, assets::kMaxVertexInfluences);
    for (auto& inf : influences)
    {
        for (std::size_t k = kLimit; k < assets::kMaxVertexInfluences; ++k)
        {
            inf.weights[k] = 0.0f;
            inf.boneIndices[k] = 0;
        }

        float sum = 0.0f;
        for (std::size_t k = 0; k < kLimit; ++k)
        {
            if (inf.weights[k] < 0.0f) inf.weights[k] = 0.0f;
            sum += inf.weights[k];
        }
        if (sum > 1e-6f)
        {
            for (std::size_t k = 0; k < kLimit; ++k)
            {
                inf.weights[k] /= sum;
            }
        }
    }
}

void SkinningEngine::SmoothWeights(
    const assets::MeshData& bindMesh,
    std::vector<assets::VertexSkinInfluence>& influences,
    float factor)
{
    if (influences.size() != bindMesh.vertices.size() || bindMesh.indices.size() < 3)
    {
        return;
    }

    const float blend = math::Clamp(factor, 0.0f, 1.0f);
    std::vector<std::vector<std::uint32_t>> adj(bindMesh.vertices.size());
    for (std::size_t i = 0; i + 2 < bindMesh.indices.size(); i += 3)
    {
        const std::uint32_t i0 = bindMesh.indices[i];
        const std::uint32_t i1 = bindMesh.indices[i + 1];
        const std::uint32_t i2 = bindMesh.indices[i + 2];
        if (i0 < adj.size() && i1 < adj.size() && i2 < adj.size())
        {
            adj[i0].push_back(i1); adj[i0].push_back(i2);
            adj[i1].push_back(i0); adj[i1].push_back(i2);
            adj[i2].push_back(i0); adj[i2].push_back(i1);
        }
    }

    auto original = influences;
    for (std::size_t v = 0; v < bindMesh.vertices.size(); ++v)
    {
        if (adj[v].empty()) continue;

        std::unordered_map<std::uint32_t, float> accum;
        for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
        {
            if (original[v].weights[k] > 0.0f)
            {
                accum[original[v].boneIndices[k]] += original[v].weights[k] * (1.0f - blend);
            }
        }

        const float invNeighbors = blend / static_cast<float>(adj[v].size());
        for (const std::uint32_t nb : adj[v])
        {
            for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
            {
                if (original[nb].weights[k] > 0.0f)
                {
                    accum[original[nb].boneIndices[k]] += original[nb].weights[k] * invNeighbors;
                }
            }
        }

        std::vector<std::pair<float, std::uint32_t>> sorted;
        sorted.reserve(accum.size());
        for (const auto& [bIdx, w] : accum)
        {
            sorted.emplace_back(w, bIdx);
        }
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

        influences[v] = assets::VertexSkinInfluence{};
        for (std::size_t k = 0; k < std::min(sorted.size(), assets::kMaxVertexInfluences); ++k)
        {
            influences[v].boneIndices[k] = sorted[k].second;
            influences[v].weights[k] = sorted[k].first;
        }
    }

    NormalizeWeights(influences);
}

std::size_t SkinningEngine::MirrorWeightsX(
    const assets::MeshData& bindMesh,
    const skeleton::WorkingSkeleton& skeleton,
    std::vector<assets::VertexSkinInfluence>& influences)
{
    if (influences.size() != bindMesh.vertices.size())
    {
        return 0;
    }

    const auto& bones = skeleton.GetBones();
    std::vector<std::uint32_t> mirrorBoneMap(bones.size());
    for (std::size_t i = 0; i < bones.size(); ++i)
    {
        mirrorBoneMap[i] = static_cast<std::uint32_t>(i);
        std::string name = bones[i].name;
        auto swapStr = [](std::string& s, const std::string& a, const std::string& b) -> bool {
            if (auto p = s.find(a); p != std::string::npos) { s.replace(p, a.size(), b); return true; }
            if (auto p = s.find(b); p != std::string::npos) { s.replace(p, b.size(), a); return true; }
            return false;
        };
        if (swapStr(name, "Left", "Right") || swapStr(name, "_L", "_R") || swapStr(name, ".L", ".R"))
        {
            if (const auto* target = skeleton.FindBoneByName(name))
            {
                for (std::size_t j = 0; j < bones.size(); ++j)
                {
                    if (bones[j].id == target->id)
                    {
                        mirrorBoneMap[i] = static_cast<std::uint32_t>(j);
                        break;
                    }
                }
            }
        }
    }

    std::size_t mirroredVerts = 0;
    const auto srcInfluences = influences;
    for (std::size_t v = 0; v < bindMesh.vertices.size(); ++v)
    {
        if (bindMesh.vertices[v].position.x >= -1e-4f)
        {
            continue;
        }
        const math::Vec3 targetPos(-bindMesh.vertices[v].position.x, bindMesh.vertices[v].position.y, bindMesh.vertices[v].position.z);
        std::size_t bestIdx = v;
        float bestDistSq = std::numeric_limits<float>::max();
        for (std::size_t cand = 0; cand < bindMesh.vertices.size(); ++cand)
        {
            const math::Vec3 d = bindMesh.vertices[cand].position - targetPos;
            const float dSq = glm::dot(d, d);
            if (dSq < bestDistSq)
            {
                bestDistSq = dSq;
                bestIdx = cand;
            }
        }

        if (bestIdx != v)
        {
            assets::VertexSkinInfluence mirrored = srcInfluences[bestIdx];
            for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
            {
                if (mirrored.boneIndices[k] < mirrorBoneMap.size())
                {
                    mirrored.boneIndices[k] = mirrorBoneMap[mirrored.boneIndices[k]];
                }
            }
            influences[v] = mirrored;
            ++mirroredVerts;
        }
    }
    return mirroredVerts;
}

SkinWeightStats SkinningEngine::InspectWeights(
    const std::vector<assets::VertexSkinInfluence>& influences,
    std::size_t boneCount)
{
    SkinWeightStats stats;
    stats.totalVertices = influences.size();
    for (const auto& inf : influences)
    {
        float sum = 0.0f;
        std::size_t active = 0;
        for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
        {
            if (inf.weights[k] > 1e-5f)
            {
                ++active;
                sum += inf.weights[k];
                if (inf.boneIndices[k] >= boneCount)
                {
                    ++stats.invalidBoneRefs;
                }
            }
        }
        stats.maxInfluencesUsed = std::max(stats.maxInfluencesUsed, active);
        if (sum > 1e-4f)
        {
            ++stats.skinnedVertices;
            if (std::abs(sum - 1.0f) > 1e-2f)
            {
                ++stats.unnormalizedVertices;
            }
        }
        else
        {
            ++stats.unskinnedVertices;
        }
    }
    return stats;
}

std::vector<float> SkinningEngine::ExtractBoneWeightHeatmap(
    const std::vector<assets::VertexSkinInfluence>& influences,
    std::size_t boneIndex)
{
    std::vector<float> weights(influences.size(), 0.0f);
    for (std::size_t v = 0; v < influences.size(); ++v)
    {
        float sum = 0.0f;
        for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
        {
            if (influences[v].boneIndices[k] == boneIndex)
            {
                sum += influences[v].weights[k];
            }
        }
        weights[v] = math::Clamp(sum, 0.0f, 1.0f);
    }
    return weights;
}

} // namespace lrb::skinning
