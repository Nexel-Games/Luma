#pragma once

#include <cstdint>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

// Uniform-grid neighbor structure with exact (collision-free) cell lookup.
//
// Neighbor searches scale with local particle density rather than the total
// particle count: particles are bucketed by uniform cell (cellSize >= smoothing
// radius) and only the 27 adjacent cells are visited per query.
//
// The CPU reference grid sorts a 64-bit packed cell key exactly, so lookups
// have no hash collisions and are deterministic (used by automated tests).
// The GPU solver mirrors the same key math in FluidSpatialHash.comp with a
// fixed-size hash table plus collision verification.
class FluidSpatialGrid {
public:
    struct CellRange {
        u64 key = 0;      // Packed cell coordinates (see CellKey).
        u32 start = 0;    // First index in sortedIndices.
        u32 count = 0;    // Number of particles in the cell.
    };

    void Reset(f32 cellSize);

    // Rebuilds the grid from particle positions. `count` particles are
    // considered active (indices [0, count)).
    void Build(const Math::Vec3* positions, u32 count);

    u32 ActiveCellCount() const { return static_cast<u32>(m_cells.size()); }
    f32 CellSize() const { return m_cellSize; }

    // Iterates every particle index in the 27 cells adjacent to (and including)
    // the cell containing `position`, invoking f(index) per neighbor.
    template <typename Fn>
    void ForEachNeighbor(Math::Vec3 position, Fn&& f) const {
        const Math::Vec3 base = CellCoord(position);
        for (i32 dz = -1; dz <= 1; ++dz) {
            for (i32 dy = -1; dy <= 1; ++dy) {
                for (i32 dx = -1; dx <= 1; ++dx) {
                    const i64 cx = static_cast<i64>(base.x) + dx;
                    const i64 cy = static_cast<i64>(base.y) + dy;
                    const i64 cz = static_cast<i64>(base.z) + dz;
                    const u64 key = PackCell(cx, cy, cz);
                    if (const CellRange* range = FindCell(key)) {
                        const u32 end = range->start + range->count;
                        for (u32 i = range->start; i < end; ++i) f(m_sortedIndices[i]);
                    }
                }
            }
        }
    }

    // Number of neighbors in the adjacent cells for `position` (diagnostics).
    u32 NeighborCount(Math::Vec3 position) const;

    // ---------------------------------------------------------------------------
    // Cell key math — shared verbatim with the GPU spatial-hash shader.
    // Coordinates are clamped to a wide positive range so negative world
    // positions produce stable, unique keys.
    // ---------------------------------------------------------------------------
    static constexpr i64 kCellCoordMin = -(1LL << 20);
    static constexpr i64 kCellCoordMax = (1LL << 20) - 1;

    static u64 PackCell(i64 cx, i64 cy, i64 cz) {
        const u64 ux = static_cast<u64>(cx - kCellCoordMin);
        const u64 uy = static_cast<u64>(cy - kCellCoordMin);
        const u64 uz = static_cast<u64>(cz - kCellCoordMin);
        return (ux << 42) | (uy << 21) | uz;
    }

    static Math::Vec3 CellCoord(Math::Vec3 worldPos, f32 cellSize);

private:
    Math::Vec3 CellCoord(Math::Vec3 worldPos) const { return CellCoord(worldPos, m_cellSize); }
    const CellRange* FindCell(u64 key) const;

    f32 m_cellSize = 0.2f;
    std::vector<u32> m_sortedIndices;  // Particle indices grouped by cell.
    std::vector<CellRange> m_cells;    // Sorted by key for binary search.
};

}  // namespace Luma::Fluid