#include "Luma/Terrain/TerrainStreaming.h"

#include <algorithm>
#include <cmath>

namespace Luma::Terrain {
namespace {

f32 RectDistance(const Math::Vec2& p, f32 minX, f32 minZ, f32 maxX, f32 maxZ) {
    const f32 nx = std::clamp(p.x, minX, maxX);
    const f32 nz = std::clamp(p.y, minZ, maxZ);
    const f32 dx = p.x - nx, dz = p.y - nz;
    return std::sqrt(dx * dx + dz * dz);
}

}  // namespace

u32 LodForDistance(f32 centreDistance, const StreamingConfig& cfg) {
    if (centreDistance <= cfg.lod0Distance) return 0;
    if (cfg.lodStepDistance <= 0.0f) return cfg.maxLod;
    const f32 steps = (centreDistance - cfg.lod0Distance) / cfg.lodStepDistance;
    const u32 lod = 1u + static_cast<u32>(std::floor(steps));
    return std::min(lod, cfg.maxLod);
}

u32 ProxyCountX(const TerrainConfig& terrain, u32 proxyComponents) {
    const u32 g = std::max(proxyComponents, 1u);
    return (terrain.numComponentsX + g - 1) / g;
}

u32 ProxyCountY(const TerrainConfig& terrain, u32 proxyComponents) {
    const u32 g = std::max(proxyComponents, 1u);
    return (terrain.numComponentsY + g - 1) / g;
}

std::vector<CellState> ComputeDesiredCells(const TerrainConfig& terrain,
                                           const Math::Vec2& cameraLocalXZ,
                                           const StreamingConfig& cfg, u32 proxyComponents) {
    std::vector<CellState> cells;
    if (terrain.numComponentsX == 0 || terrain.numComponentsY == 0 ||
        terrain.sectionSizeQuads == 0)
        return cells;

    const u32 g = std::max(proxyComponents, 1u);
    const f32 compSize = static_cast<f32>(terrain.sectionSizeQuads) * terrain.quadSize;
    const f32 originX = -terrain.ExtentX() * 0.5f;
    const f32 originZ = -terrain.ExtentY() * 0.5f;

    const u32 proxiesX = ProxyCountX(terrain, g), proxiesY = ProxyCountY(terrain, g);
    for (u32 py = 0; py < proxiesY; ++py) {
        for (u32 px = 0; px < proxiesX; ++px) {
            const u32 cx0 = px * g, cy0 = py * g;
            const u32 cx1 = std::min(cx0 + g, terrain.numComponentsX);
            const u32 cy1 = std::min(cy0 + g, terrain.numComponentsY);
            const f32 pMinX = originX + static_cast<f32>(cx0) * compSize;
            const f32 pMinZ = originZ + static_cast<f32>(cy0) * compSize;
            const f32 pMaxX = originX + static_cast<f32>(cx1) * compSize;
            const f32 pMaxZ = originZ + static_cast<f32>(cy1) * compSize;
            if (RectDistance(cameraLocalXZ, pMinX, pMinZ, pMaxX, pMaxZ) > cfg.loadRadius) continue;

            for (u32 cy = cy0; cy < cy1; ++cy) {
                for (u32 cx = cx0; cx < cx1; ++cx) {
                    const f32 minX = originX + static_cast<f32>(cx) * compSize;
                    const f32 minZ = originZ + static_cast<f32>(cy) * compSize;
                    const f32 ccx = minX + compSize * 0.5f, ccz = minZ + compSize * 0.5f;
                    const f32 cdx = cameraLocalXZ.x - ccx, cdz = cameraLocalXZ.y - ccz;
                    CellState s;
                    s.cx = static_cast<i32>(cx);
                    s.cy = static_cast<i32>(cy);
                    s.proxyX = static_cast<i32>(px);
                    s.proxyY = static_cast<i32>(py);
                    s.centreDistance = std::sqrt(cdx * cdx + cdz * cdz);
                    s.lod = LodForDistance(s.centreDistance, cfg);
                    cells.push_back(s);
                }
            }
        }
    }
    std::sort(cells.begin(), cells.end(),
              [](const CellState& a, const CellState& b) { return a.centreDistance < b.centreDistance; });
    return cells;
}

}  // namespace Luma::Terrain
