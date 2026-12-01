#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Terrain/TerrainTypes.h"

// World Partition decision layer: given the camera and a streaming budget, decide
// which terrain components (cells) should be resident and at what LOD. This is the
// pure, testable policy; the renderer/asset layer acts on the result (load/unload
// cell meshes, pick the LOD index). Distances are in terrain-local XZ (the camera
// transformed into terrain space), matching TerrainData's centered local frame.

namespace Luma::Terrain {

struct StreamingConfig {
    f32 loadRadius = 512.0f;     // cells whose nearest edge is within this load
    f32 lod0Distance = 64.0f;    // nearer than this (cell centre) -> LOD 0
    f32 lodStepDistance = 128.0f;// each further step of this -> +1 LOD
    u32 maxLod = 4;
};

struct CellState {
    i32 cx = 0;          // component column
    i32 cy = 0;          // component row
    u32 lod = 0;         // chosen level of detail
    f32 centreDistance = 0.0f;  // camera->cell-centre horizontal distance
    i32 proxyX = 0;      // streaming proxy (World Partition grid cell) owning it
    i32 proxyY = 0;
};

// LOD for a cell whose centre is `centreDistance` from the camera.
u32 LodForDistance(f32 centreDistance, const StreamingConfig& cfg);

// Number of streaming proxies along each axis when proxies group
// `proxyComponents` x `proxyComponents` components (Unreal: World Partition
// Grid Size). The last proxy on an axis may be partial.
u32 ProxyCountX(const TerrainConfig& terrain, u32 proxyComponents);
u32 ProxyCountY(const TerrainConfig& terrain, u32 proxyComponents);

// Desired resident cells (+ their LOD) for the given camera position in terrain
// local space. Residency is decided per streaming proxy (a proxy loads when its
// nearest edge is within loadRadius, and then all its components load); LOD is
// chosen per component. Cells are returned nearest-first. Empty if the terrain
// is degenerate. proxyComponents 1 = every component is its own proxy.
std::vector<CellState> ComputeDesiredCells(const TerrainConfig& terrain,
                                           const Math::Vec2& cameraLocalXZ,
                                           const StreamingConfig& cfg,
                                           u32 proxyComponents = 1);

}  // namespace Luma::Terrain
