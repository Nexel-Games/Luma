// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Assets/CharacterDocument.hpp"

#include <cstddef>
#include <vector>

namespace lrb::skinning
{

struct SkinWeightStats
{
    std::size_t totalVertices = 0;
    std::size_t skinnedVertices = 0;
    std::size_t unskinnedVertices = 0;
    std::size_t unnormalizedVertices = 0;
    std::size_t invalidBoneRefs = 0;
    std::size_t maxInfluencesUsed = 0;
};

struct WorkingMeshSkin
{
    std::vector<assets::VertexSkinInfluence> influences;
    std::vector<assets::Vertex> deformedVertices;
};

} // namespace lrb::skinning
