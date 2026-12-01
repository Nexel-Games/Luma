#include <Luma/CRXSH/SoftBody/SoftBodySimulator.hpp>
#include <set>
#include <cmath>
#include <algorithm>

namespace Luma::CRXSH::SoftBody {

void Tetrahedron::solve(std::vector<Particles::Particle>& particles, Real dt) noexcept {
    Particles::Particle& p1 = particles[indices[0]];
    Particles::Particle& p2 = particles[indices[1]];
    Particles::Particle& p3 = particles[indices[2]];
    Particles::Particle& p4 = particles[indices[3]];

    const Real w1 = p1.invMass;
    const Real w2 = p2.invMass;
    const Real w3 = p3.invMass;
    const Real w4 = p4.invMass;
    const Real totalW = w1 + w2 + w3 + w4;
    if (totalW <= Math::Epsilon) return;

    const Math::Vec3 x21 = p2.position - p1.position;
    const Math::Vec3 x31 = p3.position - p1.position;
    const Math::Vec3 x41 = p4.position - p1.position;

    const Real currentVolume = (x21.dot(x31.cross(x41))) * (Real(1.0) / 6.0f);
    const Real C = currentVolume - restVolume;

    const Real alphaTilde = compliance / (dt * dt);

    const Math::Vec3 g2 = (x31.cross(x41)) * (Real(1.0) / 6.0f);
    const Math::Vec3 g3 = (x41.cross(x21)) * (Real(1.0) / 6.0f);
    const Math::Vec3 g4 = (x21.cross(x31)) * (Real(1.0) / 6.0f);
    const Math::Vec3 g1 = -(g2 + g3 + g4);

    const Real denom = w1 * g1.lengthSquared() +
                       w2 * g2.lengthSquared() +
                       w3 * g3.lengthSquared() +
                       w4 * g4.lengthSquared() + alphaTilde;

    if (denom <= Math::Epsilon) return;

    const Real deltaLambda = (-C - alphaTilde * lambda) / denom;
    lambda += deltaLambda;

    p1.position += g1 * (w1 * deltaLambda);
    p2.position += g2 * (w2 * deltaLambda);
    p3.position += g3 * (w3 * deltaLambda);
    p4.position += g4 * (w4 * deltaLambda);
}

SoftBodySimulator::SoftBodySimulator(const SoftBodyDesc& desc) {
    reset(desc);
}

void SoftBodySimulator::reset(const SoftBodyDesc& desc) {
    m_desc = desc;
    m_groundCollision = desc.groundCollision;
    m_groundY = desc.groundY;
    m_solverIterations = desc.solverIterations;
    generateLattice();
}

void SoftBodySimulator::generateLattice() {
    m_particles.clear();
    m_edgeConstraints.clear();
    m_tetrahedra.clear();
    m_surfaceIndices.clear();

    const uint32_t nx = std::max(2u, m_desc.resolutionX);
    const uint32_t ny = std::max(2u, m_desc.resolutionY);
    const uint32_t nz = std::max(2u, m_desc.resolutionZ);
    const uint32_t totalVertices = nx * ny * nz;

    m_particles.resize(totalVertices);
    const Real particleMass = m_desc.totalMass / static_cast<Real>(totalVertices);
    const Real invMass = Real(1.0) / particleMass;

    const Real dx = (m_desc.halfExtents.x * 2.0f) / static_cast<Real>(nx - 1);
    const Real dy = (m_desc.halfExtents.y * 2.0f) / static_cast<Real>(ny - 1);
    const Real dz = (m_desc.halfExtents.z * 2.0f) / static_cast<Real>(nz - 1);

    auto getIdx = [nx, ny](uint32_t i, uint32_t j, uint32_t k) {
        return (k * ny + j) * nx + i;
    };

    // 1. Create particles
    for (uint32_t k = 0; k < nz; ++k) {
        Real lz = (static_cast<Real>(k) - static_cast<Real>(nz - 1) * 0.5f) * dz;
        for (uint32_t j = 0; j < ny; ++j) {
            Real ly = (static_cast<Real>(j) - static_cast<Real>(ny - 1) * 0.5f) * dy;
            for (uint32_t i = 0; i < nx; ++i) {
                Real lx = (static_cast<Real>(i) - static_cast<Real>(nx - 1) * 0.5f) * dx;
                const uint32_t idx = getIdx(i, j, k);

                Particles::Particle& p = m_particles[idx];
                p.position = m_desc.center + Math::Vec3{lx, ly, lz};
                p.prevPosition = p.position;
                p.velocity = Math::Vec3::zero();
                p.invMass = invMass;
            }
        }
    }

    // 2. Generate 5-tetrahedra decomposition per hexahedral cell
    std::set<std::pair<uint32_t, uint32_t>> uniqueEdges;
    auto addEdge = [&](uint32_t a, uint32_t b) {
        if (a == b) return;
        auto p = std::minmax(a, b);
        if (uniqueEdges.insert(p).second) {
            Real rest = (m_particles[a].position - m_particles[b].position).length();
            m_edgeConstraints.push_back({a, b, rest, m_desc.edgeCompliance, 0.0f});
        }
    };

    auto addTet = [&](uint32_t i0, uint32_t i1, uint32_t i2, uint32_t i3) {
        Tetrahedron tet;
        tet.indices = {i0, i1, i2, i3};
        const Math::Vec3 x21 = m_particles[i1].position - m_particles[i0].position;
        const Math::Vec3 x31 = m_particles[i2].position - m_particles[i0].position;
        const Math::Vec3 x41 = m_particles[i3].position - m_particles[i0].position;
        tet.restVolume = std::abs((x21.dot(x31.cross(x41))) * (Real(1.0) / 6.0f));
        tet.compliance = m_desc.volumeCompliance;
        tet.lambda = 0.0f;
        m_tetrahedra.push_back(tet);

        // Add 6 edges of tetrahedron
        addEdge(i0, i1); addEdge(i0, i2); addEdge(i0, i3);
        addEdge(i1, i2); addEdge(i2, i3); addEdge(i3, i1);
    };

    for (uint32_t k = 0; k < nz - 1; ++k) {
        for (uint32_t j = 0; j < ny - 1; ++j) {
            for (uint32_t i = 0; i < nx - 1; ++i) {
                const uint32_t v0 = getIdx(i,     j,     k);
                const uint32_t v1 = getIdx(i + 1, j,     k);
                const uint32_t v2 = getIdx(i,     j + 1, k);
                const uint32_t v3 = getIdx(i + 1, j + 1, k);
                const uint32_t v4 = getIdx(i,     j,     k + 1);
                const uint32_t v5 = getIdx(i + 1, j,     k + 1);
                const uint32_t v6 = getIdx(i,     j + 1, k + 1);
                const uint32_t v7 = getIdx(i + 1, j + 1, k + 1);

                addTet(v0, v1, v3, v5);
                addTet(v0, v3, v2, v6);
                addTet(v0, v4, v5, v6);
                addTet(v3, v5, v7, v6);
                addTet(v0, v3, v6, v5);
            }
        }
    }

    // 3. Extract boundary surface faces for rendering
    auto addQuad = [&](uint32_t q0, uint32_t q1, uint32_t q2, uint32_t q3) {
        m_surfaceIndices.push_back(q0);
        m_surfaceIndices.push_back(q1);
        m_surfaceIndices.push_back(q2);

        m_surfaceIndices.push_back(q0);
        m_surfaceIndices.push_back(q2);
        m_surfaceIndices.push_back(q3);
    };

    // Front (k = 0) and Back (k = nz - 1)
    for (uint32_t j = 0; j < ny - 1; ++j) {
        for (uint32_t i = 0; i < nx - 1; ++i) {
            addQuad(getIdx(i, j, 0), getIdx(i, j + 1, 0), getIdx(i + 1, j + 1, 0), getIdx(i + 1, j, 0));
            addQuad(getIdx(i, j, nz - 1), getIdx(i + 1, j, nz - 1), getIdx(i + 1, j + 1, nz - 1), getIdx(i, j + 1, nz - 1));
        }
    }
    // Bottom (j = 0) and Top (j = ny - 1)
    for (uint32_t k = 0; k < nz - 1; ++k) {
        for (uint32_t i = 0; i < nx - 1; ++i) {
            addQuad(getIdx(i, 0, k), getIdx(i + 1, 0, k), getIdx(i + 1, 0, k + 1), getIdx(i, 0, k + 1));
            addQuad(getIdx(i, ny - 1, k), getIdx(i, ny - 1, k + 1), getIdx(i + 1, ny - 1, k + 1), getIdx(i + 1, ny - 1, k));
        }
    }
    // Left (i = 0) and Right (i = nx - 1)
    for (uint32_t k = 0; k < nz - 1; ++k) {
        for (uint32_t j = 0; j < ny - 1; ++j) {
            addQuad(getIdx(0, j, k), getIdx(0, j, k + 1), getIdx(0, j + 1, k + 1), getIdx(0, j + 1, k));
            addQuad(getIdx(nx - 1, j, k), getIdx(nx - 1, j + 1, k), getIdx(nx - 1, j + 1, k + 1), getIdx(nx - 1, j, k + 1));
        }
    }

    m_initialTotalVolume = computeTotalVolume();
}

Real SoftBodySimulator::computeTotalVolume() const noexcept {
    Real volume = 0.0f;
    for (const auto& tet : m_tetrahedra) {
        const Math::Vec3& p1 = m_particles[tet.indices[0]].position;
        const Math::Vec3& p2 = m_particles[tet.indices[1]].position;
        const Math::Vec3& p3 = m_particles[tet.indices[2]].position;
        const Math::Vec3& p4 = m_particles[tet.indices[3]].position;

        const Math::Vec3 x21 = p2 - p1;
        const Math::Vec3 x31 = p3 - p1;
        const Math::Vec3 x41 = p4 - p1;

        volume += std::abs((x21.dot(x31.cross(x41))) * (Real(1.0) / 6.0f));
    }
    return volume;
}

Real SoftBodySimulator::computeVolumeErrorFraction() const noexcept {
    if (m_initialTotalVolume <= Math::Epsilon) return 0.0f;
    return std::abs(computeTotalVolume() - m_initialTotalVolume) / m_initialTotalVolume;
}

Math::Vec3 SoftBodySimulator::computeCenterOfMass() const noexcept {
    if (m_particles.empty()) return Math::Vec3::zero();
    Math::Vec3 com = Math::Vec3::zero();
    for (const auto& p : m_particles) {
        com += p.position;
    }
    return com * (Real(1.0) / static_cast<Real>(m_particles.size()));
}

void SoftBodySimulator::step(Real dt, const Math::Vec3& gravity) {
    if (dt <= Math::Epsilon || m_particles.empty()) return;

    // 1. External forces & prediction
    for (auto& p : m_particles) {
        if (p.isPinned()) continue;

        p.velocity += gravity * dt;
        p.prevPosition = p.position;
        p.position += p.velocity * dt;
    }

    // Reset multipliers
    for (auto& e : m_edgeConstraints) e.lambda = 0.0f;
    for (auto& t : m_tetrahedra) t.lambda = 0.0f;

    // 2. Solve XPBD constraints
    for (uint32_t iter = 0; iter < m_solverIterations; ++iter) {
        for (auto& e : m_edgeConstraints) {
            e.solve(m_particles, dt);
        }
        for (auto& t : m_tetrahedra) {
            t.solve(m_particles, dt);
        }
        solveCollisions();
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

void SoftBodySimulator::solveCollisions() {
    constexpr Real skin = 0.03f;

    for (auto& p : m_particles) {
        if (p.isPinned()) continue;

        // Ground plane
        if (m_groundCollision && p.position.y < (m_groundY + skin)) {
            p.position.y = m_groundY + skin;
        }

        // Spheres
        for (const auto& sphere : m_sphereColliders) {
            const Math::Vec3 diff = p.position - sphere.center;
            const Real dist = diff.length();
            const Real targetRadius = sphere.radius + skin;
            if (dist < targetRadius && dist > Math::Epsilon) {
                p.position = sphere.center + (diff / dist) * targetRadius;
            }
        }

        // Boxes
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

void SoftBodySimulator::extractRenderMesh(
    std::vector<Math::Vec3>& outPositions,
    std::vector<Math::Vec3>& outNormals,
    std::vector<uint32_t>& outIndices) const
{
    outPositions.resize(m_particles.size());
    outNormals.assign(m_particles.size(), Math::Vec3::zero());

    for (size_t i = 0; i < m_particles.size(); ++i) {
        outPositions[i] = m_particles[i].position;
    }

    const size_t triCount = m_surfaceIndices.size() / 3;
    for (size_t t = 0; t < triCount; ++t) {
        const uint32_t i0 = m_surfaceIndices[t * 3 + 0];
        const uint32_t i1 = m_surfaceIndices[t * 3 + 1];
        const uint32_t i2 = m_surfaceIndices[t * 3 + 2];

        const Math::Vec3& p0 = m_particles[i0].position;
        const Math::Vec3& p1 = m_particles[i1].position;
        const Math::Vec3& p2 = m_particles[i2].position;

        const Math::Vec3 triNormal = (p1 - p0).cross(p2 - p0);
        outNormals[i0] += triNormal;
        outNormals[i1] += triNormal;
        outNormals[i2] += triNormal;
    }

    for (auto& n : outNormals) {
        n = n.safeNormalize(Math::Vec3::up());
    }

    outIndices = m_surfaceIndices;
}

void SoftBodySimulator::applyCentralForce(const Math::Vec3& force) noexcept {
    if (m_particles.empty()) return;
    const Math::Vec3 fPerP = force * (Real(1.0) / static_cast<Real>(m_particles.size()));
    for (auto& p : m_particles) {
        if (!p.isPinned() && p.invMass > Real(0.0)) {
            p.velocity += fPerP * p.invMass;
        }
    }
}

void SoftBodySimulator::applyCentralImpulse(const Math::Vec3& impulse) noexcept {
    if (m_particles.empty()) return;
    const Math::Vec3 impPerP = impulse * (Real(1.0) / static_cast<Real>(m_particles.size()));
    for (auto& p : m_particles) {
        if (!p.isPinned() && p.invMass > Real(0.0)) {
            p.velocity += impPerP * p.invMass;
        }
    }
}

void SoftBodySimulator::setStiffness(Real stiffness, Real volumePreservation) noexcept {
    m_desc.setSoftness(stiffness, volumePreservation);
    for (auto& e : m_edgeConstraints) {
        e.compliance = m_desc.edgeCompliance;
    }
    for (auto& t : m_tetrahedra) {
        t.compliance = m_desc.volumeCompliance;
    }
}

Math::AABB SoftBodySimulator::computeAABB() const noexcept {
    if (m_particles.empty()) return Math::AABB{Math::Vec3::zero(), Math::Vec3::zero()};
    Math::Vec3 minP = m_particles[0].position;
    Math::Vec3 maxP = minP;
    for (const auto& p : m_particles) {
        minP = minP.min(p.position);
        maxP = maxP.max(p.position);
    }
    return Math::AABB{minP, maxP};
}

Math::Transform SoftBodySimulator::computePrincipalTransform() const noexcept {
    Math::Transform t;
    t.position = computeCenterOfMass();
    t.rotation = Math::Quat::identity();
    return t;
}

} // namespace Luma::CRXSH::SoftBody
