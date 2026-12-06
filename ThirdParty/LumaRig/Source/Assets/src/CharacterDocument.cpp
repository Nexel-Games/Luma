// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Assets/CharacterDocument.hpp"

#include <algorithm>
#include <limits>

namespace lrb::assets
{

std::uint32_t SkeletonData::FindBoneIndex(const std::string& name) const noexcept
{
    for (const auto& bone : bones)
    {
        if (bone.name == name)
        {
            return bone.index;
        }
    }
    return kInvalidBoneIndex;
}

std::size_t CharacterDocument::GetTotalVertexCount() const noexcept
{
    std::size_t total = 0;
    for (const auto& mesh : meshes)
    {
        total += mesh.vertices.size();
    }
    return total;
}

std::size_t CharacterDocument::GetTotalTriangleCount() const noexcept
{
    std::size_t total = 0;
    for (const auto& mesh : meshes)
    {
        total += mesh.indices.size() / 3;
    }
    return total;
}

void CharacterDocument::RecomputeBounds() noexcept
{
    math::Vec3 bMin(std::numeric_limits<float>::max());
    math::Vec3 bMax(std::numeric_limits<float>::lowest());
    bool anyVertex = false;

    for (const auto& mesh : meshes)
    {
        for (const auto& v : mesh.vertices)
        {
            bMin = glm::min(bMin, v.position);
            bMax = glm::max(bMax, v.position);
            anyVertex = true;
        }
    }

    if (!anyVertex && !skeleton.bones.empty())
    {
        for (const auto& bone : skeleton.bones)
        {
            const math::Vec3 p(bone.globalBindMatrix[3]);
            bMin = glm::min(bMin, p);
            bMax = glm::max(bMax, p);
            anyVertex = true;
        }
    }

    bounds.valid = anyVertex;
    if (anyVertex)
    {
        bounds.min = bMin;
        bounds.max = bMax;
    }
    else
    {
        bounds.min = math::Vec3(0.0f);
        bounds.max = math::Vec3(0.0f);
    }
}

} // namespace lrb::assets
