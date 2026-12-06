#include "Luma/Fluid/FluidSpatialGrid.h"

#include <algorithm>
#include <cmath>

namespace Luma::Fluid {

Math::Vec3 FluidSpatialGrid::CellCoord(Math::Vec3 worldPos, f32 cellSize) {
    const f32 inv = cellSize > 0.0f ? 1.0f / cellSize : 0.0f;
    const auto toCoord = [inv](f32 v) -> i64 {
        if (!std::isfinite(v)) return kCellCoordMin;
        const f32 c = std::floor(v * inv);
        if (!(c >= static_cast<f32>(kCellCoordMin))) return kCellCoordMin;
        if (c > static_cast<f32>(kCellCoordMax)) return kCellCoordMax;
        return static_cast<i64>(c);
    };
    return {static_cast<f32>(toCoord(worldPos.x)),
            static_cast<f32>(toCoord(worldPos.y)),
            static_cast<f32>(toCoord(worldPos.z))};
}

void FluidSpatialGrid::Reset(f32 cellSize) {
    m_cellSize = std::max(cellSize, 1e-4f);
    m_cells.clear();
    m_sortedIndices.clear();
}

const FluidSpatialGrid::CellRange* FluidSpatialGrid::FindCell(u64 key) const {
    // m_cells is sorted ascending by key.
    auto it = std::lower_bound(m_cells.begin(), m_cells.end(), key,
                               [](const CellRange& c, u64 k) { return c.key < k; });
    if (it != m_cells.end() && it->key == key) return &*it;
    return nullptr;
}

void FluidSpatialGrid::Build(const Math::Vec3* positions, u32 count) {
    m_cells.clear();
    m_sortedIndices.clear();
    if (!positions || count == 0) return;

    // Degenerate ordering: sort particle indices by packed cell key.
    m_sortedIndices.resize(count);
    for (u32 i = 0; i < count; ++i) m_sortedIndices[i] = i;
    std::sort(m_sortedIndices.begin(), m_sortedIndices.end(),
              [positions, this](u32 a, u32 b) {
                  const Math::Vec3 ca = CellCoord(positions[a]);
                  const Math::Vec3 cb = CellCoord(positions[b]);
                  const u64 ka = PackCell(static_cast<i64>(ca.x), static_cast<i64>(ca.y),
                                          static_cast<i64>(ca.z));
                  const u64 kb = PackCell(static_cast<i64>(cb.x), static_cast<i64>(cb.y),
                                          static_cast<i64>(cb.z));
                  return ka < kb;
              });

    // Compact into contiguous cell ranges.
    m_cells.reserve(count / 4 + 1);
    for (u32 i = 0; i < count;) {
        const Math::Vec3 c = CellCoord(positions[m_sortedIndices[i]]);
        const u64 key = PackCell(static_cast<i64>(c.x), static_cast<i64>(c.y),
                                 static_cast<i64>(c.z));
        u32 j = i + 1;
        while (j < count) {
            const Math::Vec3 cj = CellCoord(positions[m_sortedIndices[j]]);
            if (PackCell(static_cast<i64>(cj.x), static_cast<i64>(cj.y), static_cast<i64>(cj.z)) != key) {
                break;
            }
            ++j;
        }
        m_cells.push_back(CellRange{key, i, j - i});
        i = j;
    }
}

u32 FluidSpatialGrid::NeighborCount(Math::Vec3 position) const {
    u32 n = 0;
    ForEachNeighbor(position, [&n](u32) { ++n; });
    return n;
}

}  // namespace Luma::Fluid