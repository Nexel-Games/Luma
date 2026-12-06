#pragma once

#include "Luma/RHI/MeshData.h"
#include "Luma/Terrain/TerrainData.h"

// Builds render geometry from terrain height data. Output is the engine's generic
// MeshData (position/normal/tangent/uv0), so terrain feeds the normal mesh upload
// path; a dedicated terrain shader later reads the layer weightmaps for splatting.
//
// LOD decimates the vertex grid by a power-of-two stride (lod 0 = full detail).
// The sampled range always includes its boundary vertices, so two components (or
// the whole terrain) built at the SAME lod share identical edges. Crack-free
// Neighbours at DIFFERENT LODs can open T-junction cracks along a shared edge;
// a skirt (a strip hanging `skirtDepth` below every border edge, normals copied
// from the edge) hides them without any knowledge of the neighbours.

namespace Luma::Terrain {

// Whole-landscape mesh at a uniform LOD. uv0 is world-local XZ (textures tile in
// world units); one section named "Terrain".
MeshData BuildTerrainMesh(const TerrainData& terrain, u32 lod = 0);

// One component (section) of the landscape, vertex range
// [cx*sectionSizeQuads .. (cx+1)*sectionSizeQuads] inclusive on each axis.
// skirtDepth > 0 adds the crack-hiding skirt.
MeshData BuildComponentMesh(const TerrainData& terrain, u32 cx, u32 cy, u32 lod = 0,
                            f32 skirtDepth = 0.0f);

}  // namespace Luma::Terrain
