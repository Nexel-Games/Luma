#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <vector>

namespace Luma::CRXSH::Destruction {

struct ShardDesc {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 halfExtents{0.4f, 0.4f, 0.4f};
    Real mass{3.0f};
};

struct DestructibleDesc {
    Math::Vec3 origin{0.0f, 0.0f, 0.0f};
    Real damageThreshold{20.0f}; // Min impact impulse to fracture
    Real blastRadius{3.5f};      // Radius of destruction around impact
};

class LUMA_API DestructibleCompound {
public:
    explicit DestructibleCompound(const DestructibleDesc& desc = {});

    void addShard(const ShardDesc& shard, PhysicsWorld& world);

    // Applies impact impulse at world coordinates; fractures shards within blastRadius
    bool applyDamage(const Math::Vec3& hitPoint, Real impulseMagnitude, PhysicsWorld& world);

    [[nodiscard]] size_t getShardCount() const noexcept { return m_shardBodies.size(); }
    [[nodiscard]] size_t getFracturedCount() const noexcept { return m_fracturedCount; }
    [[nodiscard]] bool isFractured() const noexcept { return m_fracturedCount > 0; }
    [[nodiscard]] bool isFullyDestroyed() const noexcept { return m_fracturedCount == m_shardBodies.size() && !m_shardBodies.empty(); }
    [[nodiscard]] const std::vector<BodyHandle>& getShardBodies() const noexcept { return m_shardBodies; }
    [[nodiscard]] const std::vector<Math::Vec3>& getShardExtents() const noexcept { return m_shardExtents; }

    // Factory helper to spawn a pre-fractured stone column / pillar
    static DestructibleCompound createPillar(
        PhysicsWorld& world,
        const Math::Vec3& basePos,
        uint32_t levels = 4,
        uint32_t segmentsPerLevel = 3);

private:
    DestructibleDesc m_desc;
    std::vector<BodyHandle> m_shardBodies;
    std::vector<Math::Vec3> m_shardExtents;
    std::vector<bool> m_isFractured;
    size_t m_fracturedCount{0};
};

} // namespace Luma::CRXSH::Destruction
