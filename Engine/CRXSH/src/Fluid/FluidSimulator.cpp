#include <Luma/CRXSH/Fluid/FluidSimulator.hpp>
#include <chrono>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH::Fluid {

FluidSimulator::FluidSimulator(const FluidDesc& desc) {
    reset(desc);
}

void FluidSimulator::reset(const FluidDesc& desc) {
    m_desc = desc;
    m_kernels.setRadius(desc.kernelRadius);
    m_grid.setCellSize(desc.kernelRadius);
    clearParticles();
}

uint32_t FluidSimulator::addParticle(const Math::Vec3& position, const Math::Vec3& velocity) {
    const uint32_t id = static_cast<uint32_t>(m_particles.size());
    FluidParticle p;
    p.position = position;
    p.predictedPosition = position;
    p.velocity = velocity;
    p.density = m_desc.restDensity;
    p.lambda = 0.0f;

    m_particles.push_back(p);
    m_predictedPositions.push_back(position);
    m_deltas.push_back(Math::Vec3::zero());
    m_neighbors.push_back({});
    return id;
}

void FluidSimulator::spawnBlock(const Math::Vec3& minCorner, const Math::Vec3& maxCorner, Real spacing) {
    if (spacing <= Math::Epsilon) return;

    for (Real z = minCorner.z; z <= maxCorner.z; z += spacing) {
        for (Real y = minCorner.y; y <= maxCorner.y; y += spacing) {
            for (Real x = minCorner.x; x <= maxCorner.x; x += spacing) {
                // Add slight jitter to avoid planar grid singularities
                Real jx = (static_cast<Real>(rand() % 100) / 100.0f - 0.5f) * spacing * 0.1f;
                Real jy = (static_cast<Real>(rand() % 100) / 100.0f - 0.5f) * spacing * 0.1f;
                Real jz = (static_cast<Real>(rand() % 100) / 100.0f - 0.5f) * spacing * 0.1f;
                addParticle(Math::Vec3{x + jx, y + jy, z + jz});
            }
        }
    }
}

void FluidSimulator::clearParticles() {
    m_particles.clear();
    m_predictedPositions.clear();
    m_deltas.clear();
    m_neighbors.clear();
    m_stats = FluidStats{};
}

void FluidSimulator::updateNeighborGrid() {
    const uint32_t count = static_cast<uint32_t>(m_particles.size());
    m_grid.clear(count);

    for (uint32_t i = 0; i < count; ++i) {
        m_predictedPositions[i] = m_particles[i].predictedPosition;
        m_grid.insert(i, m_predictedPositions[i]);
    }

    const Real h = m_kernels.getRadius();
    for (uint32_t i = 0; i < count; ++i) {
        m_neighbors[i].clear();
        m_grid.forEachNeighbor(m_predictedPositions[i], h, m_predictedPositions, [&](uint32_t neighborIdx, Real distSq) {
            (void)distSq;
            m_neighbors[i].push_back(neighborIdx);
        });
    }
}

void FluidSimulator::step(Real dt, const Math::Vec3& gravity) {
    if (dt <= Math::Epsilon || m_particles.empty()) return;

    auto startTime = std::chrono::high_resolution_clock::now();

    const uint32_t count = static_cast<uint32_t>(m_particles.size());

    // 1. Predict unconstrained positions
    for (uint32_t i = 0; i < count; ++i) {
        FluidParticle& p = m_particles[i];
        p.velocity += gravity * dt;
        p.predictedPosition = p.position + p.velocity * dt;
    }

    // 2. Build spatial hash and neighbor lists
    updateNeighborGrid();

    // 3. Iterative PBF density constraint solve
    for (uint32_t iter = 0; iter < m_desc.solverIterations; ++iter) {
        solveDensityConstraints(dt);
        solveBoundaryCollisions();
    }

    // 4. Update velocities and apply viscosity
    Real maxVelSq = 0.0f;
    for (uint32_t i = 0; i < count; ++i) {
        FluidParticle& p = m_particles[i];
        p.velocity = (p.predictedPosition - p.position) / dt;
        Real vSq = p.velocity.lengthSquared();
        if (vSq > maxVelSq) maxVelSq = vSq;
    }

    applyViscosity();

    // 5. Update final positions
    for (uint32_t i = 0; i < count; ++i) {
        m_particles[i].position = m_particles[i].predictedPosition;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    std::chrono::duration<Real, std::milli> elapsed = endTime - startTime;

    // 6. Record diagnostics & stats
    m_stats.particleCount = count;
    m_stats.maxVelocity = std::sqrt(maxVelSq);
    m_stats.stepTimeMs = elapsed.count();

    Real totalDensityError = 0.0f;
    for (uint32_t i = 0; i < count; ++i) {
        totalDensityError += std::abs(m_particles[i].density - m_desc.restDensity) / m_desc.restDensity;
    }
    m_stats.avgDensityError = totalDensityError / static_cast<Real>(count);
}

void FluidSimulator::solveDensityConstraints(Real dt) {
    (void)dt;
    const uint32_t count = static_cast<uint32_t>(m_particles.size());
    const Real invRestDensity = Real(1.0) / m_desc.restDensity;
    constexpr Real relaxationEpsilon = 100.0f; // CFM relaxation parameter

    // Tensile instability reference kernel value
    const Real wDeltaQ = m_kernels.poly6(0.01f * m_kernels.getRadiusSq());

    // Phase A: Compute densities and lambdas
    for (uint32_t i = 0; i < count; ++i) {
        Real density = 0.0f;
        const Math::Vec3& pi = m_particles[i].predictedPosition;

        for (uint32_t j : m_neighbors[i]) {
            const Math::Vec3 diff = pi - m_particles[j].predictedPosition;
            density += m_desc.particleMass * m_kernels.poly6(diff.lengthSquared());
        }

        m_particles[i].density = density;

        // Constraint C = max(0, rho / rho0 - 1)
        const Real C = std::max(Real(0.0), density * invRestDensity - Real(1.0));

        if (C <= Math::Epsilon) {
            m_particles[i].lambda = 0.0f;
            continue;
        }

        // Sum gradient magnitudes
        Math::Vec3 gradI = Math::Vec3::zero();
        Real sumGradSq = 0.0f;

        for (uint32_t j : m_neighbors[i]) {
            if (i == j) continue;
            const Math::Vec3 diff = pi - m_particles[j].predictedPosition;
            const Math::Vec3 gradJ = m_kernels.spikyGradient(diff, diff.lengthSquared()) * (m_desc.particleMass * invRestDensity);
            gradI += gradJ;
            sumGradSq += gradJ.lengthSquared();
        }
        sumGradSq += gradI.lengthSquared();

        m_particles[i].lambda = -C / (sumGradSq + relaxationEpsilon);
    }

    // Phase B: Compute position corrections
    for (uint32_t i = 0; i < count; ++i) {
        Math::Vec3 delta = Math::Vec3::zero();
        const Math::Vec3& pi = m_particles[i].predictedPosition;
        const Real lambdaI = m_particles[i].lambda;

        for (uint32_t j : m_neighbors[i]) {
            if (i == j) continue;
            const Math::Vec3 diff = pi - m_particles[j].predictedPosition;
            const Real distSq = diff.lengthSquared();

            // Artificial pressure to prevent particle clumping (tensile instability)
            Real sCorr = 0.0f;
            if (wDeltaQ > Math::Epsilon) {
                const Real ratio = m_kernels.poly6(distSq) / wDeltaQ;
                sCorr = -Real(0.001) * (ratio * ratio * ratio * ratio);
            }

            const Math::Vec3 grad = m_kernels.spikyGradient(diff, distSq);
            delta += grad * ((lambdaI + m_particles[j].lambda + sCorr) * invRestDensity);
        }

        m_deltas[i] = delta;
    }

    // Phase C: Apply deltas
    for (uint32_t i = 0; i < count; ++i) {
        m_particles[i].predictedPosition += m_deltas[i];
    }
}

void FluidSimulator::applyViscosity() {
    if (m_desc.viscosity <= Math::Epsilon) return;

    const uint32_t count = static_cast<uint32_t>(m_particles.size());
    std::vector<Math::Vec3> deltaV(count, Math::Vec3::zero());

    for (uint32_t i = 0; i < count; ++i) {
        const Math::Vec3& pi = m_particles[i].predictedPosition;
        const Math::Vec3& vi = m_particles[i].velocity;

        for (uint32_t j : m_neighbors[i]) {
            if (i == j) continue;
            const Math::Vec3 diff = pi - m_particles[j].predictedPosition;
            const Real distSq = diff.lengthSquared();
            const Real w = m_kernels.poly6(distSq);

            const Real neighborDensity = std::max(m_desc.restDensity * 0.1f, m_particles[j].density);
            deltaV[i] += (m_particles[j].velocity - vi) * (m_desc.viscosity * (m_desc.particleMass / neighborDensity) * w);
        }
    }

    for (uint32_t i = 0; i < count; ++i) {
        m_particles[i].velocity += deltaV[i];
    }
}

void FluidSimulator::solveBoundaryCollisions() {
    constexpr Real particleRadius = 0.04f;

    for (auto& p : m_particles) {
        Math::Vec3& pos = p.predictedPosition;

        // Container boundary AABB
        if (m_desc.enableContainerBounds) {
            const Math::Vec3 minBound = m_desc.containerBounds.min + Math::Vec3{particleRadius};
            const Math::Vec3 maxBound = m_desc.containerBounds.max - Math::Vec3{particleRadius};

            if (pos.x < minBound.x) { pos.x = minBound.x; p.velocity.x *= -m_desc.boundaryRestitution; }
            if (pos.x > maxBound.x) { pos.x = maxBound.x; p.velocity.x *= -m_desc.boundaryRestitution; }
            if (pos.y < minBound.y) { pos.y = minBound.y; p.velocity.y *= -m_desc.boundaryRestitution; }
            if (pos.y > maxBound.y) { pos.y = maxBound.y; p.velocity.y *= -m_desc.boundaryRestitution; }
            if (pos.z < minBound.z) { pos.z = minBound.z; p.velocity.z *= -m_desc.boundaryRestitution; }
            if (pos.z > maxBound.z) { pos.z = maxBound.z; p.velocity.z *= -m_desc.boundaryRestitution; }
        }

        // Spherical obstacles
        for (const auto& sphere : m_sphereColliders) {
            const Math::Vec3 diff = pos - sphere.center;
            const Real dist = diff.length();
            const Real targetRadius = sphere.radius + particleRadius;
            if (dist < targetRadius && dist > Math::Epsilon) {
                const Math::Vec3 normal = diff / dist;
                pos = sphere.center + normal * targetRadius;
                // Deflect velocity
                const Real vn = p.velocity.dot(normal);
                if (vn < 0.0f) {
                    p.velocity -= normal * (vn * (1.0f + m_desc.boundaryRestitution));
                }
            }
        }

        // Box obstacles
        for (const auto& box : m_boxColliders) {
            const Math::Vec3 local = pos - box.center;
            const Math::Vec3 extents = box.halfExtents + Math::Vec3{particleRadius};

            if (std::abs(local.x) < extents.x &&
                std::abs(local.y) < extents.y &&
                std::abs(local.z) < extents.z)
            {
                const Real dx = extents.x - std::abs(local.x);
                const Real dy = extents.y - std::abs(local.y);
                const Real dz = extents.z - std::abs(local.z);

                if (dx < dy && dx < dz) {
                    pos.x = box.center.x + (local.x > 0 ? extents.x : -extents.x);
                    p.velocity.x *= -m_desc.boundaryRestitution;
                } else if (dy < dz) {
                    pos.y = box.center.y + (local.y > 0 ? extents.y : -extents.y);
                    p.velocity.y *= -m_desc.boundaryRestitution;
                } else {
                    pos.z = box.center.z + (local.z > 0 ? extents.z : -extents.z);
                    p.velocity.z *= -m_desc.boundaryRestitution;
                }
            }
        }
    }
}

void FluidSimulator::extractRenderData(
    std::vector<Math::Vec3>& outPositions,
    std::vector<Real>& outNormalizedDensities) const
{
    const size_t count = m_particles.size();
    outPositions.resize(count);
    outNormalizedDensities.resize(count);

    const Real invRest = Real(1.0) / m_desc.restDensity;
    for (size_t i = 0; i < count; ++i) {
        outPositions[i] = m_particles[i].position;
        outNormalizedDensities[i] = m_particles[i].density * invRest;
    }
}

} // namespace Luma::CRXSH::Fluid
