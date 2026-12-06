#include "Luma/ParticleCore/ParticleCoreTypes.h"

#include <cmath>
#include <cstring>

namespace Luma::ParticleCore {

u32 ParticleLayout::AddAttribute(std::string name, AttributeType type) {
    if (auto it = m_lookup.find(name); it != m_lookup.end()) {
        return it->second;
    }
    const u32 idx = static_cast<u32>(m_attributes.size());
    AttributeDesc desc;
    desc.name = name;
    desc.type = type;
    desc.offsetBytes = m_strideBytes;
    m_strideBytes += AttributeByteSize(type);
    m_lookup.emplace(std::move(name), idx);
    m_attributes.push_back(std::move(desc));
    return idx;
}

i32 ParticleLayout::FindAttribute(std::string_view name) const {
    auto it = m_lookup.find(std::string(name));
    return it != m_lookup.end() ? static_cast<i32>(it->second) : -1;
}

void ParticleRandom::Seed(u64 seed) {
    m_state = 0u;
    m_inc = (seed << 1u) | 1u;
    NextU32();
    m_state += seed;
    NextU32();
}

u32 ParticleRandom::NextU32() {
    const u64 oldstate = m_state;
    m_state = oldstate * 6364136223846793005ull + m_inc;
    const u32 xorshifted = static_cast<u32>(((oldstate >> 18u) ^ oldstate) >> 27u);
    const u32 rot = static_cast<u32>(oldstate >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((0u - rot) & 31u));
}

f32 ParticleRandom::NextFloat() {
    return static_cast<f32>(NextU32() >> 8) * (1.0f / 16777216.0f);
}

f32 ParticleRandom::Range(f32 minVal, f32 maxVal) {
    return minVal + (maxVal - minVal) * NextFloat();
}

Math::Vec3 ParticleRandom::UnitVec3() {
    const f32 z = Range(-1.0f, 1.0f);
    const f32 a = Range(0.0f, 6.283185307f);
    const f32 r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return {r * std::cos(a), z, r * std::sin(a)};
}

Math::Vec3 ParticleRandom::InUnitSphere() {
    const Math::Vec3 dir = UnitVec3();
    const f32 r = std::cbrt(NextFloat());
    return dir * r;
}

void ParticleStorage::Initialize(const ParticleLayout& layout, u32 maxCapacity) {
    m_layout = layout;
    m_capacity = maxCapacity;
    m_droppedSpawns = 0;

    m_generations.assign(m_capacity, 1u);
    m_aliveFlags.assign(m_capacity, 0u);
    m_slotToAliveIdx.assign(m_capacity, UINT32_MAX);
    m_aliveSlots.clear();
    m_aliveSlots.reserve(m_capacity);

    m_freeSlots.clear();
    m_freeSlots.reserve(m_capacity);
    for (u32 i = m_capacity; i > 0; --i) {
        m_freeSlots.push_back(i - 1);
    }

    const auto& attrs = m_layout.Attributes();
    m_attributeBuffers.resize(attrs.size());
    for (usize i = 0; i < attrs.size(); ++i) {
        const usize bytes = static_cast<usize>(AttributeByteSize(attrs[i].type)) * m_capacity;
        m_attributeBuffers[i].assign(bytes, 0u);
    }
}

void ParticleStorage::Clear() {
    for (u32 slot : m_aliveSlots) {
        m_aliveFlags[slot] = 0u;
        m_slotToAliveIdx[slot] = UINT32_MAX;
        ++m_generations[slot];
        m_freeSlots.push_back(slot);
    }
    m_aliveSlots.clear();
    m_droppedSpawns = 0;
}

ParticleID ParticleStorage::Allocate() {
    if (m_freeSlots.empty()) {
        ++m_droppedSpawns;
        return {};
    }
    const u32 slot = m_freeSlots.back();
    m_freeSlots.pop_back();
    m_aliveFlags[slot] = 1u;
    m_slotToAliveIdx[slot] = static_cast<u32>(m_aliveSlots.size());
    m_aliveSlots.push_back(slot);
    return {slot, m_generations[slot]};
}

void ParticleStorage::Free(ParticleID id) {
    if (!IsAlive(id)) return;
    const u32 slot = id.index;
    const u32 aliveIdx = m_slotToAliveIdx[slot];
    const u32 lastSlot = m_aliveSlots.back();

    m_aliveSlots[aliveIdx] = lastSlot;
    m_slotToAliveIdx[lastSlot] = aliveIdx;
    m_aliveSlots.pop_back();

    m_aliveFlags[slot] = 0u;
    m_slotToAliveIdx[slot] = UINT32_MAX;
    ++m_generations[slot];
    m_freeSlots.push_back(slot);
}

bool ParticleStorage::IsAlive(ParticleID id) const {
    return id.index < m_capacity && m_aliveFlags[id.index] != 0u && m_generations[id.index] == id.generation;
}

PoolStatistics ParticleStorage::Stats() const {
    PoolStatistics s;
    s.capacity = m_capacity;
    s.activeCount = static_cast<u32>(m_aliveSlots.size());
    s.freeCount = static_cast<u32>(m_freeSlots.size());
    s.droppedSpawns = m_droppedSpawns;
    s.memoryBytes = m_layout.EstimateMemoryBytes(m_capacity);
    return s;
}

f32* ParticleStorage::FloatData(u32 attrIdx) {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<f32*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
const f32* ParticleStorage::FloatData(u32 attrIdx) const {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<const f32*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
Math::Vec2* ParticleStorage::Vec2Data(u32 attrIdx) {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<Math::Vec2*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
const Math::Vec2* ParticleStorage::Vec2Data(u32 attrIdx) const {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<const Math::Vec2*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
Math::Vec3* ParticleStorage::Vec3Data(u32 attrIdx) {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<Math::Vec3*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
const Math::Vec3* ParticleStorage::Vec3Data(u32 attrIdx) const {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<const Math::Vec3*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
Math::Vec4* ParticleStorage::Vec4Data(u32 attrIdx) {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<Math::Vec4*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
const Math::Vec4* ParticleStorage::Vec4Data(u32 attrIdx) const {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<const Math::Vec4*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
u32* ParticleStorage::UintData(u32 attrIdx) {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<u32*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}
const u32* ParticleStorage::UintData(u32 attrIdx) const {
    return attrIdx < m_attributeBuffers.size()
               ? reinterpret_cast<const u32*>(m_attributeBuffers[attrIdx].data())
               : nullptr;
}

u64 SpatialHashGrid::HashCell(i32 cx, i32 cy, i32 cz) {
    const u64 x = static_cast<u64>(static_cast<u32>(cx)) * 73856093ull;
    const u64 y = static_cast<u64>(static_cast<u32>(cy)) * 19349663ull;
    const u64 z = static_cast<u64>(static_cast<u32>(cz)) * 83492791ull;
    return x ^ y ^ z;
}

void SpatialHashGrid::Clear(f32 cellSize) {
    m_cellSize = std::max(0.05f, cellSize);
    m_invCellSize = 1.0f / m_cellSize;
    m_cells.clear();
}

void SpatialHashGrid::Insert(u32 particleSlot, const Math::Vec3& position) {
    const i32 cx = static_cast<i32>(std::floor(position.x * m_invCellSize));
    const i32 cy = static_cast<i32>(std::floor(position.y * m_invCellSize));
    const i32 cz = static_cast<i32>(std::floor(position.z * m_invCellSize));
    m_cells[HashCell(cx, cy, cz)].push_back(particleSlot);
}

void SpatialHashGrid::QueryRadius(const Math::Vec3& center, f32 radius, std::vector<u32>& outSlots) const {
    outSlots.clear();
    const i32 rCells = static_cast<i32>(std::ceil(std::max(0.0f, radius) * m_invCellSize));
    const i32 cx0 = static_cast<i32>(std::floor(center.x * m_invCellSize));
    const i32 cy0 = static_cast<i32>(std::floor(center.y * m_invCellSize));
    const i32 cz0 = static_cast<i32>(std::floor(center.z * m_invCellSize));

    for (i32 dz = -rCells; dz <= rCells; ++dz) {
        for (i32 dy = -rCells; dy <= rCells; ++dy) {
            for (i32 dx = -rCells; dx <= rCells; ++dx) {
                auto it = m_cells.find(HashCell(cx0 + dx, cy0 + dy, cz0 + dz));
                if (it != m_cells.end()) {
                    outSlots.insert(outSlots.end(), it->second.begin(), it->second.end());
                }
            }
        }
    }
}

}  // namespace Luma::ParticleCore
