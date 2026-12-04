#include "Luma/Fluid/Solvers/CPUReferenceSolver.h"

#include <algorithm>
#include <cmath>

#include "Luma/Fluid/FluidKernels.h"
#include "Luma/Fluid/IFluidCollisionField.h"

namespace Luma::Fluid {

namespace {

Math::Vec3 SafeNormalize(Math::Vec3 v, Math::Vec3 fallback = {0.0f, 1.0f, 0.0f}) {
    const f32 len2 = Math::Dot(v, v);
    if (!(len2 > 1e-12f) || !std::isfinite(len2)) return fallback;
    const f32 inv = 1.0f / std::sqrt(len2);
    const Math::Vec3 out = v * inv;
    if (!std::isfinite(out.x) || !std::isfinite(out.y) || !std::isfinite(out.z)) return fallback;
    return out;
}

bool IsFiniteVec(Math::Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Mean kernel sum of a full cubic lattice at the configured spacing, scaled by
// particle mass. This is the density the density constraint targets; using the
// measured lattice density keeps C_i == 0 at rest regardless of h / spacing.
f32 MeasureLatticeDensity(f32 spacing, f32 h, f32 mass) {
    const i32 n = static_cast<i32>(std::ceil(h / spacing)) + 1;
    f32 sum = 0.0f;
    for (i32 z = -n; z <= n; ++z) {
        for (i32 y = -n; y <= n; ++y) {
            for (i32 x = -n; x <= n; ++x) {
                const f32 px = static_cast<f32>(x) * spacing;
                const f32 py = static_cast<f32>(y) * spacing;
                const f32 pz = static_cast<f32>(z) * spacing;
                const f32 r2 = px * px + py * py + pz * pz;
                if (r2 >= h * h) continue;
                sum += Kernels::Poly6(r2, h);
            }
        }
    }
    return sum * mass;
}

}  // namespace

bool CPUReferenceSolver::Initialize(const FluidSimulationConfig& config, const FluidMaterial& material) {
    FluidSimulationConfig cfg = config;
    cfg.Sanitize();
    if (!cfg.Validate()) return false;
    m_config = cfg;
    m_material = material;
    m_restDensity = MeasureLatticeDensity(m_config.particleSpacing, m_config.smoothingRadius,
                                          m_config.EffectiveMass());
    if (!(m_restDensity > 0.0f)) m_restDensity = 1.0f;
    // CFM (constraint force mixing): regularization that keeps corrections
    // bounded for surface particles with very few neighbors. Scaled to the
    // lambda gradient magnitude so it is resolution independent.
    const f32 gradientScale = m_config.EffectiveMass() / m_restDensity;
    const f32 gradRef = std::abs(Kernels::SpikyGrad(0.5f * m_config.smoothingRadius,
                                                    m_config.smoothingRadius));
    m_cfmEpsilon = std::max(1e-12f, 0.02f * gradientScale * gradientScale *
                                        static_cast<f32>(m_config.maxNeighborsPerParticle) *
                                        gradRef * gradRef);
    m_sCorr = std::clamp(m_material.surfaceTension, 0.0f, 4.0f);
    m_grid.Reset(std::max(m_config.smoothingRadius, 1e-3f));
    m_stats = FluidStatistics{};
    m_guardEvents = 0;
    m_initialized = true;
    return true;
}

void CPUReferenceSolver::Shutdown() {
    m_initialized = false;
}

void CPUReferenceSolver::Reset() {
    m_stats = FluidStatistics{};
    m_guardEvents = 0;
    m_lastOverflow = 0;
}

void CPUReferenceSolver::ApplyForces(FluidDomain& domain, f32 dt) {
    FluidParticlePool& p = domain.pool;
    const f32 gscale = std::isfinite(m_material.gravityScale) ? m_material.gravityScale : 1.0f;
    const bool gravity = m_config.enableGravity;
    const f32 maxV = m_config.maxVelocity;

    for (u32 i = 0; i < p.activeCount; ++i) {
        if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
        Math::Vec3 accel{0.0f, 0.0f, 0.0f};
        if (gravity) accel = accel + domain.config.gravity * gscale;
        // External force fields (accumulated on CPU before the substep).
        for (u32 f = 0; f < domain.forces.size(); ++f) {
            const FluidForceDesc& fd = domain.forces[f];
            if (!fd.enabled) continue;
            const Math::Vec3 d = p.predictedPosition[i] - fd.center;
            const f32 dist = std::sqrt(Math::Dot(d, d));
            if (dist > fd.radius) continue;
            const f32 t = dist / std::max(fd.radius, 1e-4f);
            const f32 falloff = std::max(0.0f, 1.0f - t * t);
            Math::Vec3 dir = SafeNormalize(fd.direction, {0.0f, -1.0f, 0.0f});
            accel = accel + dir * (fd.strength * falloff);
            if (std::abs(fd.radialStrength) > 1e-6f) {
                const Math::Vec3 radial = SafeNormalize(d, {0.0f, 1.0f, 0.0f});
                accel = accel + radial * (fd.radialStrength * falloff);
            }
        }
        Math::Vec3 v = p.velocity[i] + accel * dt;
        const f32 sp2 = Math::Dot(v, v);
        if (!(sp2 <= maxV * maxV)) {
            v = SafeNormalize(v, {0.0f, 0.0f, 0.0f}) * maxV;
        }
        p.velocity[i] = v;
    }
}

void CPUReferenceSolver::SolveDensityConstraints(FluidDomain& domain, f32 dt) {
    FluidParticlePool& p = domain.pool;
    const f32 h = m_config.smoothingRadius;
    const f32 rho0 = m_restDensity;
    const f32 mass = m_config.EffectiveMass();
    const f32 gradientScale = mass / rho0;
    const u32 iterations = m_config.solverIterations;
    const u32 maxNeighbors = m_config.maxNeighborsPerParticle;

    // Build the grid once per substep at predicted positions.
    m_grid.Reset(h);
    m_grid.Build(p.predictedPosition.data(), p.activeCount);

    for (u32 iter = 0; iter < iterations; ++iter) {
        for (u32 i = 0; i < p.activeCount; ++i) {
            if (!(p.flags[i] & FluidParticlePool::kFlagActive)) {
                p.lambda[i] = 0.0f;
                continue;
            }
            const Math::Vec3 pi = p.predictedPosition[i];
            f32 rho = 0.0f;
            Math::Vec3 gradSum{0.0f, 0.0f, 0.0f};
            f32 sumGrad2 = 0.0f;

            u32 neighbors = 0;
            bool overflow = false;

            // The particle itself contributes to its density, but has no
            // constraint gradient because grad W(0) is zero.
            rho = mass * Kernels::Poly6(0.0f, h);

            m_grid.ForEachNeighbor(pi, [&](u32 j) {
                if (j == i) return;
                if (!(p.flags[j] & FluidParticlePool::kFlagActive)) return;
                const Math::Vec3 d = pi - p.predictedPosition[j];
                const f32 r2 = Math::Dot(d, d);
                if (r2 >= h * h || r2 < 1e-12f) return;
                const f32 r = std::sqrt(r2);
                const f32 w = Kernels::Poly6(r2, h);
                rho += mass * w;
                const f32 gradMag = Kernels::SpikyGrad(r, h);  // negative
                const Math::Vec3 grad = d * (-gradMag / r);
                const Math::Vec3 gradJ = grad * -gradientScale;
                sumGrad2 += Math::Dot(gradJ, gradJ);
                gradSum = gradSum - gradJ;
                ++neighbors;
                if (neighbors > maxNeighbors) overflow = true;
            });

            if (overflow) ++m_lastOverflow;
            if (neighbors == 0) {
                p.lambda[i] = 0.0f;
                continue;
            }

            const f32 ci = rho / rho0 - 1.0f;
            sumGrad2 += Math::Dot(gradSum, gradSum);
            const f32 denom = sumGrad2 + m_cfmEpsilon;
            p.lambda[i] = ci / std::max(denom, 1e-12f);

            p.density[i] = rho;
        }

        // Position corrections from (lambda_i + lambda_j + s_corr) * grad W.
        std::vector<Math::Vec3> dp(p.activeCount, Math::Vec3{0.0f, 0.0f, 0.0f});
        const f32 maxCorr = 0.25f * m_config.particleSpacing;
        const f32 scorr = m_sCorr;
        const f32 deltaQ = 0.2f * h;
        const f32 wDeltaQ = std::max(Kernels::Poly6(deltaQ * deltaQ, h), 1e-9f);

        for (u32 i = 0; i < p.activeCount; ++i) {
            if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
            const Math::Vec3 pi = p.predictedPosition[i];
            m_grid.ForEachNeighbor(pi, [&](u32 j) {
                if (j == i) return;
                if (!(p.flags[j] & FluidParticlePool::kFlagActive)) return;
                const Math::Vec3 d = pi - p.predictedPosition[j];
                const f32 r2 = Math::Dot(d, d);
                if (r2 >= h * h || r2 < 1e-12f) return;
                const f32 r = std::sqrt(r2);
                const f32 gradMag = Kernels::SpikyGrad(r, h);  // negative
                const Math::Vec3 grad = d * (-gradMag / r);
                const f32 scorrTerm = scorr > 0.0f
                    ? -scorr * std::pow(Kernels::Poly6(r2, h) / wDeltaQ, 4.0f)
                    : 0.0f;
                dp[i] = dp[i] + grad * ((p.lambda[i] + p.lambda[j] + scorrTerm) / rho0);
            });
            const f32 len = std::sqrt(Math::Dot(dp[i], dp[i]));
            if (len > maxCorr) dp[i] = dp[i] * (maxCorr / len);
            if (!IsFiniteVec(dp[i])) dp[i] = Math::Vec3{0.0f, 0.0f, 0.0f};
        }

        for (u32 i = 0; i < p.activeCount; ++i) {
            if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
            p.predictedPosition[i] = p.predictedPosition[i] + dp[i];
        }

        // Resolve solid boundaries after each correction pass.
        ResolveCollisions(domain, dt);
    }
}

void CPUReferenceSolver::ResolveCollisions(FluidDomain& domain, f32 dt) {
    LUMA_UNUSED(dt);
    FluidParticlePool& p = domain.pool;
    if (!m_config.enableCollision) return;
    const f32 radius = m_config.particleRadius;
    const f32 friction = m_config.collisionFriction;

    // Domain boundary (Collide = invisible tank walls).
    const Math::Vec3 lo = domain.bounds.Min();
    const Math::Vec3 hi = domain.bounds.Max();
    const f32 pad = m_config.boundaryPadding + radius;
    const Math::Vec3 clampedLo{lo.x + pad, lo.y + pad, lo.z + pad};
    const Math::Vec3 clampedHi{hi.x - pad, hi.y - pad, hi.z - pad};

    for (u32 i = 0; i < p.activeCount; ++i) {
        if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
        Math::Vec3& x = p.predictedPosition[i];
        p.flags[i] &= ~FluidParticlePool::kFlagCollided;

        if (domain.boundaryMode == FluidBoundaryMode::Collide) {
            Math::Vec3 normal{0.0f, 0.0f, 0.0f};
            if (x.x < clampedLo.x) { x.x = clampedLo.x; normal.x = 1.0f; }
            if (x.y < clampedLo.y) { x.y = clampedLo.y; normal.y = 1.0f; }
            if (x.z < clampedLo.z) { x.z = clampedLo.z; normal.z = 1.0f; }
            if (x.x > clampedHi.x) { x.x = clampedHi.x; normal.x = -1.0f; }
            if (x.y > clampedHi.y) { x.y = clampedHi.y; normal.y = -1.0f; }
            if (x.z > clampedHi.z) { x.z = clampedHi.z; normal.z = -1.0f; }
            if (normal.x != 0.0f || normal.y != 0.0f || normal.z != 0.0f) {
                p.flags[i] |= FluidParticlePool::kFlagCollided;
                p.velocity[i] = p.velocity[i] - normal * (Math::Dot(p.velocity[i], normal) *
                                                          std::clamp(1.0f + friction, 0.0f, 1.0f));
            }
        }
    }
}

void CPUReferenceSolver::RebuildVelocities(FluidDomain& domain, f32 dt) {
    FluidParticlePool& p = domain.pool;
    const f32 invDt = dt > 1e-6f ? 1.0f / dt : 0.0f;
    for (u32 i = 0; i < p.activeCount; ++i) {
        if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
        Math::Vec3 v = (p.predictedPosition[i] - p.prevPosition[i]) * invDt;
        if (!IsFiniteVec(v)) {
            v = Math::Vec3{0.0f, 0.0f, 0.0f};
            ++m_guardEvents;
        }
        const f32 sp2 = Math::Dot(v, v);
        if (!(sp2 <= m_config.maxVelocity * m_config.maxVelocity)) {
            v = SafeNormalize(v, {0.0f, 0.0f, 0.0f}) * m_config.maxVelocity;
        }
        p.velocity[i] = v;
        p.position[i] = p.predictedPosition[i];
        p.age[i] += dt;
    }
}

void CPUReferenceSolver::ApplyViscosityAndVorticity(FluidDomain& domain, f32 dt) {
    FluidParticlePool& p = domain.pool;
    const f32 h = m_config.smoothingRadius;
    const f32 rho0 = m_restDensity;

    // XSPH-style viscosity (smooth velocity field).
    const f32 c = std::clamp(m_material.viscosity, 0.0f, 1.0f);
    if (c > 0.0f) {
        std::vector<Math::Vec3> smooth(p.activeCount, Math::Vec3{0.0f, 0.0f, 0.0f});
        for (u32 i = 0; i < p.activeCount; ++i) {
            if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
            const Math::Vec3 pi = p.position[i];
            const Math::Vec3 vi = p.velocity[i];
            m_grid.ForEachNeighbor(pi, [&](u32 j) {
                if (j == i) return;
                if (!(p.flags[j] & FluidParticlePool::kFlagActive)) return;
                const Math::Vec3 d = pi - p.position[j];
                const f32 r2 = Math::Dot(d, d);
                if (r2 >= h * h || r2 < 1e-12f) return;
                smooth[i] = smooth[i] + (p.velocity[j] - vi) * Kernels::Poly6(r2, h);
            });
            smooth[i] = smooth[i] * (c / rho0);
        }
        for (u32 i = 0; i < p.activeCount; ++i) {
            if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
            p.velocity[i] = p.velocity[i] + smooth[i] * dt;
            if (!IsFiniteVec(p.velocity[i])) {
                p.velocity[i] = Math::Vec3{0.0f, 0.0f, 0.0f};
                ++m_guardEvents;
            }
        }
    }

    // Vorticity confinement (Miller et al.) - optional, off by default.
    const f32 eps = std::clamp(m_material.vorticityStrength, 0.0f, 4.0f);
    if (eps > 0.0f) {
        std::vector<Math::Vec3> omega(p.activeCount, Math::Vec3{0.0f, 0.0f, 0.0f});
        const f32 massOverDensity = m_config.EffectiveMass() / rho0;

        // Pass A: calculate and retain |omega| for every particle before any
        // confinement force reads neighbouring values.
        for (u32 i = 0; i < p.activeCount; ++i) {
            if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
            const Math::Vec3 pi = p.position[i];
            const Math::Vec3 vi = p.velocity[i];
            m_grid.ForEachNeighbor(pi, [&](u32 j) {
                if (j == i) return;
                if (!(p.flags[j] & FluidParticlePool::kFlagActive)) return;
                const Math::Vec3 d = pi - p.position[j];
                const f32 r = std::sqrt(Math::Dot(d, d));
                if (r >= h || r < 1e-6f) return;
                const Math::Vec3 dv = p.velocity[j] - vi;
                const Math::Vec3 grad = d * (Kernels::SpikyGrad(r, h) / r);
                omega[i] = omega[i] + Math::Cross(dv, grad) * massOverDensity;
            });
            p.vorticity[i] = std::sqrt(Math::Dot(omega[i], omega[i]));
        }

        // Pass B: take the gradient of vorticity magnitude and apply the
        // confinement force N x omega-hat.
        for (u32 i = 0; i < p.activeCount; ++i) {
            if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
            const Math::Vec3 pi = p.position[i];
            Math::Vec3 gradOmegaMag{0.0f, 0.0f, 0.0f};
            m_grid.ForEachNeighbor(pi, [&](u32 j) {
                if (j == i || !(p.flags[j] & FluidParticlePool::kFlagActive)) return;
                const Math::Vec3 d = pi - p.position[j];
                const f32 r = std::sqrt(Math::Dot(d, d));
                if (r >= h || r < 1e-6f) return;
                const Math::Vec3 grad = d * (Kernels::SpikyGrad(r, h) / r);
                gradOmegaMag = gradOmegaMag + grad * ((p.vorticity[j] - p.vorticity[i]) * massOverDensity);
            });
            const Math::Vec3 omegaHat = SafeNormalize(omega[i], {0.0f, 0.0f, 0.0f});
            if (p.vorticity[i] > 1e-6f) {
                Math::Vec3 force = Math::Cross(SafeNormalize(gradOmegaMag, {0.0f, 0.0f, 0.0f}),
                                               omegaHat) * eps * h;
                p.velocity[i] = p.velocity[i] + force * dt;
                if (!IsFiniteVec(p.velocity[i])) {
                    p.velocity[i] = Math::Vec3{0.0f, 0.0f, 0.0f};
                    ++m_guardEvents;
                }
            }
        }
    }
}

void CPUReferenceSolver::ScheduleSubstep(FluidDomain& domain, FluidComputeContext& context, f32 dt) {
    if (!m_initialized) return;
    LUMA_UNUSED(context);

    FluidParticlePool& p = domain.pool;
    for (u32 i = 0; i < p.activeCount; ++i) p.prevPosition[i] = p.position[i];

    ApplyForces(domain, dt);
    for (u32 i = 0; i < p.activeCount; ++i) {
        if (p.flags[i] & FluidParticlePool::kFlagActive)
            p.predictedPosition[i] = p.position[i] + p.velocity[i] * dt;
    }

    SolveDensityConstraints(domain, dt);
    RebuildVelocities(domain, dt);
    ApplyViscosityAndVorticity(domain, dt);

    // Commit.
    for (u32 i = 0; i < p.activeCount; ++i) {
        if (!(p.flags[i] & FluidParticlePool::kFlagActive)) continue;
        p.position[i] = p.predictedPosition[i];
        if (!IsFiniteVec(p.position[i])) {
            p.position[i] = p.prevPosition[i];
            p.velocity[i] = Math::Vec3{0.0f, 0.0f, 0.0f};
            ++m_guardEvents;
        }
    }

    ++m_stats.simulationTick;
    m_stats.activeParticles = p.activeCount;
    m_stats.capacity = p.capacity;
    m_stats.substeps = m_config.substeps;
    m_stats.solverIterations = m_config.solverIterations;
    m_stats.neighborCellOverflow = m_lastOverflow;
}

FluidStatistics CPUReferenceSolver::GetStatistics() const { return m_stats; }

std::unique_ptr<IFluidSolver> CreateFluidSolver(FluidSolverType type) {
    switch (type) {
        case FluidSolverType::PositionBasedFluids:
            return std::make_unique<CPUReferenceSolver>();
        default:
            return nullptr;
    }
}

}  // namespace Luma::Fluid
