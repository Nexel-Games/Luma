#pragma once

#include <Luma/CRXSH/Common/Result.hpp>
#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <Luma/CRXSH/Fluid/SpatialHashGrid.hpp>
#include <Luma/CRXSH/Fluid/FluidKernels.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp> // For SphereCollider, BoxCollider
#include <vector>
#include <cstdint>

namespace Luma::CRXSH::Fluid {

struct FluidDesc {
    Real restDensity{1000.0f};      // kg/m^3
    Real particleMass{1.0f};         // kg per particle
    Real kernelRadius{0.25f};        // h (smoothing length)
    Real viscosity{0.02f};           // XSPH viscosity coefficient
    Real boundaryRestitution{0.1f};  // Wall bounce damping
    Real boundaryFriction{0.05f};    // Wall friction
    uint32_t solverIterations{4};
    Math::AABB containerBounds{
        Math::Vec3{-2.0f, 0.0f, -2.0f},
        Math::Vec3{2.0f, 5.0f, 2.0f}
    };
    bool enableContainerBounds{true};
};

struct FluidStats {
    uint32_t particleCount{0};
    Real avgDensityError{0.0f}; // Average |rho - rho0| / rho0
    Real maxVelocity{0.0f};     // Peak speed (m/s)
    Real stepTimeMs{0.0f};      // CPU solve time in milliseconds
};

struct FluidParticle {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 predictedPosition{0.0f, 0.0f, 0.0f};
    Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
    Real density{1000.0f};
    Real lambda{0.0f};
};

class FluidSimulator {
public:
    explicit FluidSimulator(const FluidDesc& desc = {});

    void reset(const FluidDesc& desc);

    // Particle management
    uint32_t addParticle(const Math::Vec3& position, const Math::Vec3& velocity = Math::Vec3::zero());
    void spawnBlock(const Math::Vec3& minCorner, const Math::Vec3& maxCorner, Real spacing);
    void clearParticles();

    // Simulation step
    void step(Real dt, const Math::Vec3& gravity);

    // Obstacle colliders (one-way solid-to-fluid)
    void addSphereCollider(const Particles::SphereCollider& sphere) { m_sphereColliders.push_back(sphere); }
    void addBoxCollider(const Particles::BoxCollider& box) { m_boxColliders.push_back(box); }
    void clearColliders() {
        m_sphereColliders.clear();
        m_boxColliders.clear();
    }

    // Container boundary configuration
    void setContainerBounds(const Math::AABB& bounds, bool enabled = true) noexcept {
        m_desc.containerBounds = bounds;
        m_desc.enableContainerBounds = enabled;
    }

    // Accessors & Diagnostics
    [[nodiscard]] uint32_t getParticleCount() const noexcept { return static_cast<uint32_t>(m_particles.size()); }
    [[nodiscard]] const std::vector<FluidParticle>& getParticles() const noexcept { return m_particles; }
    [[nodiscard]] const FluidStats& getStats() const noexcept { return m_stats; }
    [[nodiscard]] const FluidDesc& getDesc() const noexcept { return m_desc; }

    // Visualization buffer (decoupled position and density coloring)
    void extractRenderData(std::vector<Math::Vec3>& outPositions,
                           std::vector<Real>& outNormalizedDensities) const;

private:
    void updateNeighborGrid();
    void solveDensityConstraints(Real dt);
    void applyViscosity();
    void solveBoundaryCollisions();

    FluidDesc m_desc;
    SPHKernels m_kernels;
    SpatialHashGrid m_grid;
    std::vector<FluidParticle> m_particles;
    std::vector<Math::Vec3> m_predictedPositions;
    std::vector<Math::Vec3> m_deltas;
    std::vector<std::vector<uint32_t>> m_neighbors;

    std::vector<Particles::SphereCollider> m_sphereColliders;
    std::vector<Particles::BoxCollider> m_boxColliders;
    FluidStats m_stats{};
};

} // namespace Luma::CRXSH::Fluid
