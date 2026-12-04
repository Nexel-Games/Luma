#include <Luma/CRXSH/Destruction/DestructibleCompound.hpp>
#include <cmath>

namespace Luma::CRXSH::Destruction {

DestructibleCompound::DestructibleCompound(const DestructibleDesc& desc)
    : m_desc(desc)
{
}

void DestructibleCompound::addShard(const ShardDesc& shard, PhysicsWorld& world) {
    RigidBodyDesc bDesc;
    bDesc.motionType = MotionType::Static; // Initially intact / static
    bDesc.transform.position = shard.position;
    bDesc.mass = shard.mass;

    auto res = world.createBody(bDesc);
    if (res.isSuccess()) {
        BodyHandle handle = res.value();

        Collision::ColliderDesc col;
        col.shape = Collision::BoxShape{shard.halfExtents};
        col.friction = 0.6f;
        col.restitution = 0.2f;
        world.setBodyCollider(handle, col);

        m_shardBodies.push_back(handle);
        m_shardExtents.push_back(shard.halfExtents);
        m_isFractured.push_back(false);
    }
}

bool DestructibleCompound::applyDamage(const Math::Vec3& hitPoint, Real impulseMagnitude, PhysicsWorld& world) {
    if (impulseMagnitude < m_desc.damageThreshold) return false;

    bool fracturedAny = false;
    for (size_t i = 0; i < m_shardBodies.size(); ++i) {
        if (m_isFractured[i]) continue;
        BodyHandle handle = m_shardBodies[i];
        if (!world.isBodyValid(handle)) continue;

        auto transRes = world.getBodyTransform(handle);
        if (!transRes.isSuccess()) continue;

        const Math::Vec3 shardPos = transRes.value().position;
        const Math::Vec3 delta = shardPos - hitPoint;
        const Real dist = delta.length();

        if (dist <= m_desc.blastRadius) {
            m_isFractured[i] = true;
            m_fracturedCount++;
            fracturedAny = true;

            // Convert shard to dynamic debris!
            // To change MotionType cleanly, destroy static body and recreate as Dynamic
            world.destroyBody(handle);

            RigidBodyDesc dynDesc;
            dynDesc.motionType = MotionType::Dynamic;
            dynDesc.transform.position = shardPos;
            dynDesc.mass = 3.0f;
            dynDesc.linearDamping = 0.05f;
            dynDesc.angularDamping = 0.05f;

            auto newRes = world.createBody(dynDesc);
            if (newRes.isSuccess()) {
                BodyHandle newHandle = newRes.value();
                m_shardBodies[i] = newHandle;

                Collision::ColliderDesc col;
                col.shape = Collision::BoxShape{m_shardExtents[i]};
                col.friction = 0.6f;
                col.restitution = 0.25f;
                world.setBodyCollider(newHandle, col);

                // Apply blast impulse
                const Real blastFactor = 1.0f - (dist / m_desc.blastRadius);
                Math::Vec3 blastDir = (delta + Math::Vec3{0.0f, 0.4f, 0.0f}).safeNormalize(Math::Vec3::up());
                const Math::Vec3 impulse = blastDir * (impulseMagnitude * blastFactor * 1.5f);

                world.applyCentralImpulse(newHandle, impulse);
                world.applyAngularImpulse(newHandle, Math::Vec3{
                    (dist * 5.0f), (dist * -3.0f), (dist * 4.0f)
                });
                world.wakeBody(newHandle);
            }
        }
    }

    return fracturedAny;
}

DestructibleCompound DestructibleCompound::createPillar(
    PhysicsWorld& world,
    const Math::Vec3& basePos,
    uint32_t levels,
    uint32_t segmentsPerLevel)
{
    DestructibleDesc dDesc;
    dDesc.origin = basePos;
    dDesc.damageThreshold = 25.0f;
    dDesc.blastRadius = 4.0f;

    DestructibleCompound pillar(dDesc);

    constexpr Real levelHeight = 0.6f;
    constexpr Real segmentHalfWidth = 0.35f;
    constexpr Real segmentHalfHeight = levelHeight * 0.5f;

    for (uint32_t lvl = 0; lvl < levels; ++lvl) {
        const Real posY = basePos.y + segmentHalfHeight + lvl * levelHeight;
        for (uint32_t seg = 0; seg < segmentsPerLevel; ++seg) {
            const Real angle = seg * (Math::Pi * 2.0f / static_cast<Real>(segmentsPerLevel));
            constexpr Real radius = 0.45f;
            const Real posX = basePos.x + std::cos(angle) * radius;
            const Real posZ = basePos.z + std::sin(angle) * radius;

            ShardDesc shard;
            shard.position = Math::Vec3{posX, posY, posZ};
            shard.halfExtents = Math::Vec3{segmentHalfWidth, segmentHalfHeight, segmentHalfWidth};
            shard.mass = 4.0f;

            pillar.addShard(shard, world);
        }
    }

    return pillar;
}

} // namespace Luma::CRXSH::Destruction
