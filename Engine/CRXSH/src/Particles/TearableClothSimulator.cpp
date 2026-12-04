#include <Luma/CRXSH/Particles/TearableClothSimulator.hpp>
#include <map>
#include <set>
#include <cmath>
#include <algorithm>

namespace Luma::CRXSH::Particles {

void TearableConstraint::solve(std::vector<Particle>& particles, Real dt) noexcept {
    if (broken) return;

    Particle& pA = particles[particleA];
    Particle& pB = particles[particleB];

    const Real wA = pA.invMass;
    const Real wB = pB.invMass;
    const Real totalW = wA + wB;
    if (totalW <= Math::Epsilon) return;

    const Math::Vec3 delta = pA.position - pB.position;
    const Real dist = delta.length();
    if (dist <= Math::Epsilon) return;

    // Rupture condition
    const Real strain = (dist - restLength) / restLength;
    if (strain > maxStrain) {
        broken = true;
        return;
    }

    const Real C = dist - restLength;
    const Real alphaTilde = compliance / (dt * dt);

    const Real deltaLambda = (-C - alphaTilde * lambda) / (totalW + alphaTilde);
    lambda += deltaLambda;

    const Math::Vec3 dir = delta / dist;
    const Math::Vec3 corr = dir * deltaLambda;

    pA.position += corr * wA;
    pB.position -= corr * wB;
}

TearableClothSimulator::TearableClothSimulator(const TearableClothDesc& desc) {
    reset(desc);
}

void TearableClothSimulator::reset(const TearableClothDesc& desc) {
    m_desc = desc;
    generateMesh();
}

void TearableClothSimulator::generateMesh() {
    m_particles.clear();
    m_constraints.clear();
    m_triangles.clear();
    m_brokenCount = 0;

    const uint32_t nx = std::max(2u, m_desc.resolutionX);
    const uint32_t nz = std::max(2u, m_desc.resolutionZ);
    const uint32_t totalParticles = nx * nz;

    m_particles.resize(totalParticles);
    const Real particleMass = m_desc.totalMass / static_cast<Real>(totalParticles);
    const Real invMass = Real(1.0) / particleMass;

    const Real dx = m_desc.width / static_cast<Real>(nx - 1);
    const Real dz = m_desc.height / static_cast<Real>(nz - 1);

    auto getIdx = [nx](uint32_t x, uint32_t z) {
        return z * nx + x;
    };

    // 1. Position particles vertically hanging down from origin
    for (uint32_t z = 0; z < nz; ++z) {
        Real posY = m_desc.origin.y - static_cast<Real>(z) * dz;
        for (uint32_t x = 0; x < nx; ++x) {
            Real posX = m_desc.origin.x + (static_cast<Real>(x) - static_cast<Real>(nx - 1) * 0.5f) * dx;
            const uint32_t idx = getIdx(x, z);

            Particle& p = m_particles[idx];
            p.position = Math::Vec3{posX, posY, m_desc.origin.z};
            p.prevPosition = p.position;
            p.velocity = Math::Vec3::zero();
            p.invMass = invMass;

            if (m_desc.pinTopEdge && z == 0) {
                p.invMass = 0.0f; // Pinned along top
            }
        }
    }

    // 2. Constraints and Triangle association map
    std::map<std::pair<uint32_t, uint32_t>, int> edgeMap;
    auto getOrAddEdge = [&](uint32_t a, uint32_t b) -> int {
        if (a == b) return -1;
        auto p = std::minmax(a, b);
        auto it = edgeMap.find(p);
        if (it != edgeMap.end()) {
            return it->second;
        }

        const Real rest = (m_particles[a].position - m_particles[b].position).length();
        int edgeIdx = static_cast<int>(m_constraints.size());
        m_constraints.push_back({a, b, rest, m_desc.compliance, m_desc.tearStrainThreshold, 0.0f, false});
        edgeMap[p] = edgeIdx;
        return edgeIdx;
    };

    for (uint32_t z = 0; z < nz - 1; ++z) {
        for (uint32_t x = 0; x < nx - 1; ++x) {
            const uint32_t v00 = getIdx(x, z);
            const uint32_t v10 = getIdx(x + 1, z);
            const uint32_t v01 = getIdx(x, z + 1);
            const uint32_t v11 = getIdx(x + 1, z + 1);

            // Triangle 1: (v00, v01, v10)
            int e0 = getOrAddEdge(v00, v01);
            int e1 = getOrAddEdge(v01, v10);
            int e2 = getOrAddEdge(v10, v00);
            m_triangles.push_back({v00, v01, v10, e0, e1, e2});

            // Triangle 2: (v10, v01, v11)
            int e3 = getOrAddEdge(v10, v01);
            int e4 = getOrAddEdge(v01, v11);
            int e5 = getOrAddEdge(v11, v10);
            m_triangles.push_back({v10, v01, v11, e3, e4, e5});
        }
    }
}

void TearableClothSimulator::pinParticle(uint32_t index, bool pinned) {
    if (index < m_particles.size()) {
        m_particles[index].invMass = pinned ? 0.0f : (Real(1.0) / (m_desc.totalMass / static_cast<Real>(m_particles.size())));
    }
}

bool TearableClothSimulator::isParticlePinned(uint32_t index) const {
    if (index >= m_particles.size()) return false;
    return m_particles[index].isPinned();
}

bool TearableClothSimulator::applyCut(const Math::Vec3& cutStart, const Math::Vec3& cutEnd) {
    bool cutAny = false;
    const Math::Vec3 cutDir = cutEnd - cutStart;
    const Real cutLen = cutDir.length();
    if (cutLen <= Math::Epsilon) return false;

    for (auto& c : m_constraints) {
        if (c.broken) continue;
        const Math::Vec3& pA = m_particles[c.particleA].position;
        const Math::Vec3& pB = m_particles[c.particleB].position;

        // Check 2D segment intersection in XY plane
        const Math::Vec3 edgeMid = (pA + pB) * 0.5f;
        const Math::Vec3 toMid = edgeMid - cutStart;
        const Real proj = toMid.dot(cutDir) / cutLen;

        if (proj >= 0.0f && proj <= cutLen) {
            const Math::Vec3 closestPt = cutStart + cutDir * (proj / cutLen);
            if ((closestPt - edgeMid).length() < 0.25f) {
                c.broken = true;
                cutAny = true;
                m_brokenCount++;
            }
        }
    }
    return cutAny;
}

void TearableClothSimulator::step(Real dt, const Math::Vec3& gravity, const WindField* wind, Real currentTime) {
    if (dt <= Math::Epsilon || m_particles.empty()) return;

    // 1. External forces & prediction
    for (auto& p : m_particles) {
        if (p.isPinned()) continue;

        Math::Vec3 aeroForce = Math::Vec3::zero();
        if (wind) {
            const Math::Vec3 windVel = wind->sample(p.position, currentTime);
            const Math::Vec3 vRel = windVel - p.velocity;
            aeroForce = vRel.safeNormalize(Math::Vec3::zero()) * (0.5f * 1.225f * vRel.lengthSquared() * 0.08f);
        }

        const Math::Vec3 totalAccel = gravity + aeroForce * p.invMass;
        p.velocity += totalAccel * dt;
        p.prevPosition = p.position;
        p.position += p.velocity * dt;
    }

    // Reset multipliers
    for (auto& c : m_constraints) {
        c.lambda = 0.0f;
    }

    // 2. Solve constraints & detect tears
    for (uint32_t iter = 0; iter < m_solverIterations; ++iter) {
        for (auto& c : m_constraints) {
            c.solve(m_particles, dt);
        }
        solveCollisions();
    }

    // Count newly broken constraints
    m_brokenCount = 0;
    for (const auto& c : m_constraints) {
        if (c.broken) m_brokenCount++;
    }

    // 3. Update velocity
    const Real dampingMul = std::clamp(Real(1.0) - m_desc.damping, Real(0.0), Real(1.0));
    for (auto& p : m_particles) {
        if (p.isPinned()) {
            p.velocity = Math::Vec3::zero();
            continue;
        }
        p.velocity = ((p.position - p.prevPosition) / dt) * dampingMul;
    }
}

void TearableClothSimulator::solveCollisions() {
    constexpr Real skin = 0.03f;

    for (auto& p : m_particles) {
        if (p.isPinned()) continue;

        if (m_groundCollision && p.position.y < (m_groundY + skin)) {
            p.position.y = m_groundY + skin;
        }

        for (const auto& sphere : m_sphereColliders) {
            const Math::Vec3 diff = p.position - sphere.center;
            const Real dist = diff.length();
            const Real targetRadius = sphere.radius + skin;
            if (dist < targetRadius && dist > Math::Epsilon) {
                p.position = sphere.center + (diff / dist) * targetRadius;
            }
        }

        for (const auto& box : m_boxColliders) {
            const Math::Vec3 local = p.position - box.center;
            const Math::Vec3 extents = box.halfExtents + Math::Vec3{skin};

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

void TearableClothSimulator::extractRenderMesh(
    std::vector<Math::Vec3>& outPositions,
    std::vector<Math::Vec3>& outNormals,
    std::vector<uint32_t>& outIndices) const
{
    outPositions.resize(m_particles.size());
    outNormals.assign(m_particles.size(), Math::Vec3::zero());

    for (size_t i = 0; i < m_particles.size(); ++i) {
        outPositions[i] = m_particles[i].position;
    }

    outIndices.clear();

    for (const auto& tri : m_triangles) {
        // If any edge of this triangle is broken, the triangle tears apart!
        bool broken = false;
        if (tri.edge0 >= 0 && m_constraints[tri.edge0].broken) broken = true;
        if (tri.edge1 >= 0 && m_constraints[tri.edge1].broken) broken = true;
        if (tri.edge2 >= 0 && m_constraints[tri.edge2].broken) broken = true;

        if (broken) continue;

        outIndices.push_back(tri.v0);
        outIndices.push_back(tri.v1);
        outIndices.push_back(tri.v2);

        const Math::Vec3& p0 = m_particles[tri.v0].position;
        const Math::Vec3& p1 = m_particles[tri.v1].position;
        const Math::Vec3& p2 = m_particles[tri.v2].position;
        const Math::Vec3 triNormal = (p1 - p0).cross(p2 - p0);

        outNormals[tri.v0] += triNormal;
        outNormals[tri.v1] += triNormal;
        outNormals[tri.v2] += triNormal;
    }

    for (auto& n : outNormals) {
        n = n.safeNormalize(Math::Vec3::up());
    }
}

} // namespace Luma::CRXSH::Particles
