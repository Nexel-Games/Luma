#include <Luma/CRXSH/Granular/GranularSimulator.hpp>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH::Granular {

GranularSimulator::GranularSimulator(const GranularDesc& desc)
    : m_desc(desc)
    , m_grid(desc.grainRadius * 2.5f, 32768)
{
}

void GranularSimulator::reset(const GranularDesc& desc) {
    m_desc = desc;
    m_grains.clear();
    m_grid.setCellSize(desc.grainRadius * 2.5f);
}

void GranularSimulator::addGrain(const Math::Vec3& position, const Math::Vec3& initialVelocity) {
    if (m_grains.size() >= m_desc.maxGrains) return;

    Grain g;
    g.position = position;
    g.velocity = initialVelocity;
    g.force = Math::Vec3::zero();
    g.radius = m_desc.grainRadius;
    g.mass = m_desc.grainMass;
    g.invMass = Real(1.0) / m_desc.grainMass;
    m_grains.push_back(g);
}

void GranularSimulator::emitGrains(const Math::Vec3& emitterPos, const Math::Vec3& direction, Real speed, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        if (m_grains.size() >= m_desc.maxGrains) break;

        const Real jitterX = (static_cast<Real>(rand() % 100) / 50.0f - 1.0f) * m_desc.grainRadius * 1.5f;
        const Real jitterZ = (static_cast<Real>(rand() % 100) / 50.0f - 1.0f) * m_desc.grainRadius * 1.5f;
        const Math::Vec3 pos = emitterPos + Math::Vec3{jitterX, 0.0f, jitterZ};

        const Math::Vec3 vel = direction.safeNormalize(Math::Vec3::down()) * speed + Math::Vec3{jitterX * 2.0f, 0.0f, jitterZ * 2.0f};
        addGrain(pos, vel);
    }
}

void GranularSimulator::step(Real dt, const Math::Vec3& gravity) {
    if (dt <= Math::Epsilon || m_grains.empty()) return;

    // 1. Build spatial hash grid
    const uint32_t grainCount = static_cast<uint32_t>(m_grains.size());
    m_grid.clear(grainCount);
    for (uint32_t i = 0; i < grainCount; ++i) {
        m_grid.insert(i, m_grains[i].position);
    }

    // Reset forces
    for (auto& g : m_grains) {
        g.force = gravity * g.mass;
    }

    // 2. Inter-grain DEM contact mechanics
    solveInterGrainContacts(dt);

    // 3. Integrate motion
    constexpr Real ambientDamping = 0.998f;
    for (auto& g : m_grains) {
        g.velocity += (g.force * g.invMass) * dt;
        g.velocity *= ambientDamping;
        g.position += g.velocity * dt;
    }

    // 4. Boundary collisions (floor and container)
    solveBoundaryContacts();
}

void GranularSimulator::solveInterGrainContacts(Real dt) {
    (void)dt;
    const uint32_t count = static_cast<uint32_t>(m_grains.size());
    const Real interactionRadius = m_desc.grainRadius * 2.0f;

    std::vector<Math::Vec3> positions(count);
    for (uint32_t i = 0; i < count; ++i) {
        positions[i] = m_grains[i].position;
    }

    for (uint32_t i = 0; i < count; ++i) {
        auto& gA = m_grains[i];

        m_grid.forEachNeighbor(gA.position, interactionRadius, positions, [&](uint32_t j, Real distSq) {
            (void)distSq;
            if (i >= j) return; // Symmetric pair

            auto& gB = m_grains[j];
            const Math::Vec3 delta = gA.position - gB.position;
            const Real dist = delta.length();
            const Real minDist = gA.radius + gB.radius;

            if (dist < minDist && dist > Math::Epsilon) {
                const Math::Vec3 normal = delta / dist;
                const Real penetration = minDist - dist;

                // Relative velocity
                const Math::Vec3 vRel = gA.velocity - gB.velocity;
                const Real vn = vRel.dot(normal);

                // Normal contact spring-damper
                const Real fn = std::max(0.0f, m_desc.contactStiffness * penetration - m_desc.contactDamping * vn);

                // Tangential friction with Mohr-Coulomb yield criterion
                const Math::Vec3 vt = vRel - normal * vn;
                const Real vtLen = vt.length();

                Math::Vec3 fTraction = Math::Vec3::zero();
                if (vtLen > Math::Epsilon) {
                    const Math::Vec3 tDir = vt / vtLen;
                    const Real maxFriction = m_desc.frictionCoeff * fn;
                    const Real ft = std::min(maxFriction, vtLen * 250.0f);
                    fTraction = -tDir * ft;
                }

                const Math::Vec3 totalContactForce = normal * fn + fTraction;
                gA.force += totalContactForce;
                gB.force -= totalContactForce;
            }
        });
    }
}

void GranularSimulator::solveBoundaryContacts() {
    for (auto& g : m_grains) {
        // Floor contact at boundsMin.y
        if (g.position.y < (m_desc.boundsMin.y + g.radius)) {
            g.position.y = m_desc.boundsMin.y + g.radius;
            if (g.velocity.y < 0.0f) {
                g.velocity.y = -g.velocity.y * m_desc.restitution;
            }
            // Tangential Coulomb friction on ground
            g.velocity.x *= (1.0f - m_desc.frictionCoeff * 0.15f);
            g.velocity.z *= (1.0f - m_desc.frictionCoeff * 0.15f);
        }

        // Sidewall bounds clamping
        if (g.position.x < (m_desc.boundsMin.x + g.radius)) {
            g.position.x = m_desc.boundsMin.x + g.radius;
            g.velocity.x = std::abs(g.velocity.x) * m_desc.restitution;
        } else if (g.position.x > (m_desc.boundsMax.x - g.radius)) {
            g.position.x = m_desc.boundsMax.x - g.radius;
            g.velocity.x = -std::abs(g.velocity.x) * m_desc.restitution;
        }

        if (g.position.z < (m_desc.boundsMin.z + g.radius)) {
            g.position.z = m_desc.boundsMin.z + g.radius;
            g.velocity.z = std::abs(g.velocity.z) * m_desc.restitution;
        } else if (g.position.z > (m_desc.boundsMax.z - g.radius)) {
            g.position.z = m_desc.boundsMax.z - g.radius;
            g.velocity.z = -std::abs(g.velocity.z) * m_desc.restitution;
        }
    }
}

Real GranularSimulator::computePileHeight() const noexcept {
    if (m_grains.empty()) return 0.0f;
    Real maxY = m_desc.boundsMin.y;
    for (const auto& g : m_grains) {
        if (g.position.y > maxY) {
            maxY = g.position.y;
        }
    }
    return maxY - m_desc.boundsMin.y;
}

Real GranularSimulator::computeEffectiveAngleOfReposeDegrees() const noexcept {
    if (m_grains.size() < 10) return 0.0f;

    Real maxHeight = 0.0f;
    Real maxRadius = 0.01f;

    // Find center of mass
    Math::Vec3 com = Math::Vec3::zero();
    for (const auto& g : m_grains) {
        com += g.position;
    }
    com *= (1.0f / static_cast<Real>(m_grains.size()));

    for (const auto& g : m_grains) {
        const Real h = g.position.y - m_desc.boundsMin.y;
        const Real r = std::sqrt((g.position.x - com.x) * (g.position.x - com.x) + (g.position.z - com.z) * (g.position.z - com.z));
        if (h > maxHeight) maxHeight = h;
        if (r > maxRadius) maxRadius = r;
    }

    if (maxRadius <= 0.01f) return 0.0f;
    const Real angleRad = std::atan2(maxHeight, maxRadius);
    return Math::degrees(angleRad);
}

} // namespace Luma::CRXSH::Granular
