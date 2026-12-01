#include <Luma/CRXSH/Particles/RopeSimulator.hpp>
#include <cmath>
#include <algorithm>

namespace Luma::CRXSH::Particles {

RopeSimulator::RopeSimulator(const RopeDesc& desc) {
    reset(desc);
}

void RopeSimulator::reset(const RopeDesc& desc) {
    m_desc = desc;
    generateRope();
}

void RopeSimulator::generateRope() {
    m_particles.clear();
    m_distanceConstraints.clear();
    m_bendingConstraints.clear();

    const uint32_t segments = std::max(2u, m_desc.segmentCount);
    const uint32_t numParticles = segments + 1;
    m_particles.resize(numParticles);

    const Real segmentRest = m_desc.totalLength / static_cast<Real>(segments);
    const Real particleMass = m_desc.totalMass / static_cast<Real>(numParticles);
    const Real particleInvMass = Real(1.0) / particleMass;

    const Math::Vec3 delta = m_desc.endPoint - m_desc.startPoint;
    const Real initDist = delta.length();
    const Math::Vec3 dir = (initDist > Math::Epsilon) ? (delta / initDist) : Math::Vec3::unitX();

    for (uint32_t i = 0; i < numParticles; ++i) {
        const Real t = static_cast<Real>(i) / static_cast<Real>(segments);
        Particle& p = m_particles[i];
        p.position = m_desc.startPoint + dir * (t * m_desc.totalLength);
        p.prevPosition = p.position;
        p.velocity = Math::Vec3::zero();
        p.invMass = particleInvMass;
    }

    if (m_desc.pinStart) {
        m_particles[0].invMass = 0.0f;
    }
    if (m_desc.pinEnd) {
        m_particles[numParticles - 1].invMass = 0.0f;
    }

    // Distance constraints
    for (uint32_t i = 0; i < segments; ++i) {
        m_distanceConstraints.push_back({i, i + 1, segmentRest, m_desc.compliance, 0.0f});
    }

    // Bending constraints
    for (uint32_t i = 0; i < segments - 1; ++i) {
        m_bendingConstraints.push_back({i, i + 1, i + 2, segmentRest * 2.0f, m_desc.bendingCompliance, 0.0f});
    }
}

void RopeSimulator::setStartPoint(const Math::Vec3& pos) {
    if (!m_particles.empty()) {
        m_particles.front().position = pos;
        m_particles.front().prevPosition = pos;
        m_particles.front().velocity = Math::Vec3::zero();
        m_particles.front().invMass = 0.0f;
    }
}

void RopeSimulator::setEndPoint(const Math::Vec3& pos) {
    if (!m_particles.empty()) {
        m_particles.back().position = pos;
        m_particles.back().prevPosition = pos;
        m_particles.back().velocity = Math::Vec3::zero();
        m_particles.back().invMass = 0.0f;
    }
}

void RopeSimulator::pinParticle(uint32_t index, bool pinned) {
    if (index < m_particles.size()) {
        m_particles[index].invMass = pinned ? 0.0f : (Real(1.0) / (m_desc.totalMass / static_cast<Real>(m_particles.size())));
    }
}

Real RopeSimulator::computeCurrentLength() const noexcept {
    Real length = 0.0f;
    for (size_t i = 0; i + 1 < m_particles.size(); ++i) {
        length += (m_particles[i + 1].position - m_particles[i].position).length();
    }
    return length;
}

Real RopeSimulator::computeLengthErrorFraction() const noexcept {
    if (m_desc.totalLength <= Math::Epsilon) return 0.0f;
    const Real current = computeCurrentLength();
    return std::abs(current - m_desc.totalLength) / m_desc.totalLength;
}

void RopeSimulator::step(Real dt, const Math::Vec3& gravity, const WindField* wind, Real currentTime) {
    if (dt <= Math::Epsilon) return;

    // 1. External forces & integration
    for (size_t i = 0; i < m_particles.size(); ++i) {
        Particle& p = m_particles[i];
        if (p.isPinned()) continue;

        Math::Vec3 aeroForce = Math::Vec3::zero();
        if (wind) {
            const Math::Vec3 windVel = wind->sample(p.position, currentTime);
            const Math::Vec3 vRel = windVel - p.velocity;
            // Simple cylindrical cross section drag
            constexpr Real ropeRadius = 0.02f;
            Real segLen = m_desc.totalLength / static_cast<Real>(m_desc.segmentCount);
            Real area = 2.0f * ropeRadius * segLen;
            aeroForce = vRel.safeNormalize(Math::Vec3::zero()) * (0.5f * 1.225f * vRel.lengthSquared() * area * 1.0f);
        }

        const Math::Vec3 totalAccel = gravity + (aeroForce * p.invMass);
        p.velocity += totalAccel * dt;

        p.prevPosition = p.position;
        p.position += p.velocity * dt;
    }

    // Reset multipliers
    for (auto& c : m_distanceConstraints) c.lambda = 0.0f;
    for (auto& b : m_bendingConstraints) b.lambda = 0.0f;

    // 2. Solve constraints
    for (uint32_t iter = 0; iter < m_solverIterations; ++iter) {
        for (auto& c : m_distanceConstraints) {
            c.solve(m_particles, dt);
        }
        for (auto& b : m_bendingConstraints) {
            b.solve(m_particles, dt);
        }
        solveCollisions();
    }

    // 3. Update velocity
    const Real dampingFactor = std::clamp(Real(1.0) - m_desc.damping, Real(0.0), Real(1.0));
    for (auto& p : m_particles) {
        if (p.isPinned()) {
            p.velocity = Math::Vec3::zero();
            continue;
        }

        p.velocity = ((p.position - p.prevPosition) / dt) * dampingFactor;
    }
}

void RopeSimulator::solveCollisions() {
    constexpr Real ropeRadius = 0.02f;

    for (auto& p : m_particles) {
        if (p.isPinned()) continue;

        // Ground collision
        if (m_groundCollision && p.position.y < (m_groundY + ropeRadius)) {
            p.position.y = m_groundY + ropeRadius;
        }

        // Sphere collision
        for (const auto& sphere : m_sphereColliders) {
            const Math::Vec3 diff = p.position - sphere.center;
            const Real dist = diff.length();
            const Real targetRadius = sphere.radius + ropeRadius;
            if (dist < targetRadius && dist > Math::Epsilon) {
                p.position = sphere.center + (diff / dist) * targetRadius;
            }
        }

        // Box collision
        for (const auto& box : m_boxColliders) {
            const Math::Vec3 local = p.position - box.center;
            const Math::Vec3 extents = box.halfExtents + Math::Vec3{ropeRadius};

            if (std::abs(local.x) < extents.x &&
                std::abs(local.y) < extents.y &&
                std::abs(local.z) < extents.z)
            {
                const Real dx = extents.x - std::abs(local.x);
                const Real dy = extents.y - std::abs(local.y);
                const Real dz = extents.z - std::abs(local.z);

                if (dx < dy && dx < dz) {
                    p.position.x = box.center.x + (local.x > 0 ? extents.x : -extents.x);
                } else if (dy < dz) {
                    p.position.y = box.center.y + (local.y > 0 ? extents.y : -extents.y);
                } else {
                    p.position.z = box.center.z + (local.z > 0 ? extents.z : -extents.z);
                }
            }
        }
    }
}

void RopeSimulator::extractRenderPoints(std::vector<Math::Vec3>& outPoints) const {
    outPoints.resize(m_particles.size());
    for (size_t i = 0; i < m_particles.size(); ++i) {
        outPoints[i] = m_particles[i].position;
    }
}

} // namespace Luma::CRXSH::Particles
