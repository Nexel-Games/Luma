#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::ParticleCore {

enum class AttributeType : u8 {
    Float = 0,
    Vec2 = 1,
    Vec3 = 2,
    Vec4 = 3,
    Uint32 = 4,
    Int32 = 5,
    Bool = 6,
};

inline u32 AttributeByteSize(AttributeType t) {
    switch (t) {
        case AttributeType::Float: return 4;
        case AttributeType::Vec2: return 8;
        case AttributeType::Vec3: return 12;
        case AttributeType::Vec4: return 16;
        case AttributeType::Uint32: return 4;
        case AttributeType::Int32: return 4;
        case AttributeType::Bool: return 4;
    }
    return 4;
}

struct AttributeDesc {
    std::string name;
    AttributeType type = AttributeType::Float;
    u32 offsetBytes = 0;
};

// Configurable SoA particle attribute schema. Emitters and fluid solvers only
// allocate the attributes they actually read or write.
class ParticleLayout {
public:
    u32 AddAttribute(std::string name, AttributeType type);
    i32 FindAttribute(std::string_view name) const;
    const std::vector<AttributeDesc>& Attributes() const { return m_attributes; }
    u32 StrideBytes() const { return m_strideBytes; }
    usize EstimateMemoryBytes(u32 capacity) const {
        return static_cast<usize>(m_strideBytes) * static_cast<usize>(capacity);
    }

private:
    std::vector<AttributeDesc> m_attributes;
    std::unordered_map<std::string, u32> m_lookup;
    u32 m_strideBytes = 0;
};

struct ParticleID {
    u32 index = UINT32_MAX;
    u32 generation = 0;

    bool IsValid() const { return index != UINT32_MAX; }
    bool operator==(const ParticleID&) const = default;
};

struct PoolStatistics {
    u32 capacity = 0;
    u32 activeCount = 0;
    u32 freeCount = 0;
    u32 droppedSpawns = 0;
    usize memoryBytes = 0;
};

// Deterministic PCG32-style PRNG for particle spawning and simulation.
class ParticleRandom {
public:
    explicit ParticleRandom(u64 seed = 0x853c49e6748fea9bull) { Seed(seed); }
    void Seed(u64 seed);
    u32 NextU32();
    f32 NextFloat();  // [0, 1)
    f32 Range(f32 minVal, f32 maxVal);
    Math::Vec3 UnitVec3();
    Math::Vec3 InUnitSphere();

private:
    u64 m_state = 0x853c49e6748fea9bull;
    u64 m_inc = 0xda3e39cb94b95bdbull;
};

// Configurable SoA CPU particle storage with generational ParticleIDs,
// free-list allocation, and compact active-index tracking.
class ParticleStorage {
public:
    void Initialize(const ParticleLayout& layout, u32 maxCapacity);
    void Clear();

    ParticleID Allocate();
    void Free(ParticleID id);
    bool IsAlive(ParticleID id) const;

    const std::vector<u32>& AliveSlots() const { return m_aliveSlots; }
    u32 ActiveCount() const { return static_cast<u32>(m_aliveSlots.size()); }
    u32 Capacity() const { return m_capacity; }
    u32 GenerationOf(u32 slot) const { return slot < m_generations.size() ? m_generations[slot] : 0; }
    PoolStatistics Stats() const;

    // Typed SoA attribute access by attribute index (from ParticleLayout::AddAttribute)
    f32* FloatData(u32 attrIdx);
    const f32* FloatData(u32 attrIdx) const;
    Math::Vec2* Vec2Data(u32 attrIdx);
    const Math::Vec2* Vec2Data(u32 attrIdx) const;
    Math::Vec3* Vec3Data(u32 attrIdx);
    const Math::Vec3* Vec3Data(u32 attrIdx) const;
    Math::Vec4* Vec4Data(u32 attrIdx);
    const Math::Vec4* Vec4Data(u32 attrIdx) const;
    u32* UintData(u32 attrIdx);
    const u32* UintData(u32 attrIdx) const;

private:
    ParticleLayout m_layout;
    u32 m_capacity = 0;
    u32 m_droppedSpawns = 0;
    std::vector<u32> m_generations;
    std::vector<u8> m_aliveFlags;
    std::vector<u32> m_freeSlots;
    std::vector<u32> m_aliveSlots;
    std::vector<u32> m_slotToAliveIdx;
    std::vector<std::vector<u8>> m_attributeBuffers;
};

// Uniform spatial hash grid for O(1) neighbor queries (flocking & future fluids).
class SpatialHashGrid {
public:
    void Clear(f32 cellSize);
    void Insert(u32 particleSlot, const Math::Vec3& position);
    void QueryRadius(const Math::Vec3& center, f32 radius, std::vector<u32>& outSlots) const;
    usize CellCount() const { return m_cells.size(); }

private:
    static u64 HashCell(i32 cx, i32 cy, i32 cz);
    f32 m_cellSize = 1.0f;
    f32 m_invCellSize = 1.0f;
    std::unordered_map<u64, std::vector<u32>> m_cells;
};

// Bounded event queue preventing unrestricted feedback loops.
template <typename T>
class BoundedEventQueue {
public:
    explicit BoundedEventQueue(u32 maxCapacity = 65536) : m_maxCapacity(maxCapacity) {}

    void SetMaxCapacity(u32 cap) { m_maxCapacity = cap; }
    u32 MaxCapacity() const { return m_maxCapacity; }
    u32 DroppedCount() const { return m_dropped; }
    usize Size() const { return m_queue.size(); }

    bool Push(const T& item) {
        if (m_queue.size() >= m_maxCapacity) {
            ++m_dropped;
            return false;
        }
        m_queue.push_back(item);
        return true;
    }

    void Drain(std::vector<T>& out) {
        out.insert(out.end(), m_queue.begin(), m_queue.end());
        m_queue.clear();
    }

    void Clear() {
        m_queue.clear();
        m_dropped = 0;
    }

private:
    u32 m_maxCapacity = 65536;
    u32 m_dropped = 0;
    std::deque<T> m_queue;
};

}  // namespace Luma::ParticleCore
