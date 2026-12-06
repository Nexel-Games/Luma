#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <vector>
#include <cstdint>
#include <cmath>

namespace Luma::CRXSH::Fluid {

class SpatialHashGrid {
public:
    explicit SpatialHashGrid(Real cellSize = 0.2f, uint32_t tableSize = 65536)
        : m_cellSize(cellSize), m_invCellSize(Real(1.0) / cellSize), m_tableSize(tableSize) {
        m_head.assign(tableSize, -1);
    }

    void setCellSize(Real cellSize) noexcept {
        m_cellSize = cellSize;
        m_invCellSize = Real(1.0) / cellSize;
    }

    [[nodiscard]] Real getCellSize() const noexcept { return m_cellSize; }

    void clear(uint32_t particleCount) {
        if (m_head.size() != m_tableSize) {
            m_head.assign(m_tableSize, -1);
        } else {
            std::fill(m_head.begin(), m_head.end(), -1);
        }
        m_next.assign(particleCount, -1);
    }

    void insert(uint32_t particleIndex, const Math::Vec3& pos) {
        uint32_t hashVal = hashCoords(cellCoords(pos));
        m_next[particleIndex] = m_head[hashVal];
        m_head[hashVal] = static_cast<int32_t>(particleIndex);
    }

    template <typename Callback>
    void forEachNeighbor(const Math::Vec3& pos, Real radius, const std::vector<Math::Vec3>& particlePositions, Callback&& callback) const {
        const int32_t minX = static_cast<int32_t>(std::floor((pos.x - radius) * m_invCellSize));
        const int32_t maxX = static_cast<int32_t>(std::floor((pos.x + radius) * m_invCellSize));
        const int32_t minY = static_cast<int32_t>(std::floor((pos.y - radius) * m_invCellSize));
        const int32_t maxY = static_cast<int32_t>(std::floor((pos.y + radius) * m_invCellSize));
        const int32_t minZ = static_cast<int32_t>(std::floor((pos.z - radius) * m_invCellSize));
        const int32_t maxZ = static_cast<int32_t>(std::floor((pos.z + radius) * m_invCellSize));

        const Real radiusSq = radius * radius;

        for (int32_t z = minZ; z <= maxZ; ++z) {
            for (int32_t y = minY; y <= maxY; ++y) {
                for (int32_t x = minX; x <= maxX; ++x) {
                    const uint32_t hashVal = hashCoords(x, y, z);
                    int32_t curr = m_head[hashVal];
                    while (curr != -1) {
                        const uint32_t neighborIdx = static_cast<uint32_t>(curr);
                        const Math::Vec3 diff = pos - particlePositions[neighborIdx];
                        const Real distSq = diff.lengthSquared();
                        if (distSq <= radiusSq) {
                            callback(neighborIdx, distSq);
                        }
                        curr = m_next[curr];
                    }
                }
            }
        }
    }

private:
    struct CellCoord {
        int32_t x, y, z;
    };

    [[nodiscard]] CellCoord cellCoords(const Math::Vec3& pos) const noexcept {
        return {
            static_cast<int32_t>(std::floor(pos.x * m_invCellSize)),
            static_cast<int32_t>(std::floor(pos.y * m_invCellSize)),
            static_cast<int32_t>(std::floor(pos.z * m_invCellSize))
        };
    }

    [[nodiscard]] uint32_t hashCoords(int32_t x, int32_t y, int32_t z) const noexcept {
        constexpr uint32_t p1 = 73856093u;
        constexpr uint32_t p2 = 19349663u;
        constexpr uint32_t p3 = 83492791u;
        uint32_t n = (static_cast<uint32_t>(x) * p1) ^ (static_cast<uint32_t>(y) * p2) ^ (static_cast<uint32_t>(z) * p3);
        return n % m_tableSize;
    }

    [[nodiscard]] uint32_t hashCoords(const CellCoord& c) const noexcept {
        return hashCoords(c.x, c.y, c.z);
    }

    Real m_cellSize{0.2f};
    Real m_invCellSize{5.0f};
    uint32_t m_tableSize{65536};
    std::vector<int32_t> m_head;
    std::vector<int32_t> m_next;
};

} // namespace Luma::CRXSH::Fluid
