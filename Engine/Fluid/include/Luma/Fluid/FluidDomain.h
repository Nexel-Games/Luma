#pragma once

#include <memory>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Fluid/FluidMaterial.h"
#include "Luma/Fluid/FluidParticlePool.h"
#include "Luma/Fluid/FluidSimulationConfig.h"
#include "Luma/Fluid/FluidTypes.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

class IFluidSolver;

// ---------------------------------------------------------------------------
// Emitter / drain / force descriptors (registered per simulation domain).
// ---------------------------------------------------------------------------
enum class FluidVolumeShape : u8 {
    Box = 0,
    Sphere = 1,
};

struct FluidEmitterDesc {
    u32 id = 0;
    bool enabled = true;
    bool spawning = true;             // Latched off permanently at capacity.
    FluidVolumeShape shape = FluidVolumeShape::Box;
    Math::Vec3 center{0.0f, 0.0f, 0.0f};
    Math::Vec3 halfExtents{0.25f, 0.25f, 0.25f};  // Box
    f32 radius = 0.5f;                // Sphere
    f32 emissionRate = 5000.0f;       // Particles per second.
    Math::Vec3 initialVelocity{0.0f, 0.0f, 0.0f};
    f32 velocityJitter = 0.0f;
    f32 width = 0.0f;                 // Thickness for thin-sheet emitters.
    u16 materialId = 0;
    f32 emissionDebt = 0.0f;          // Fractional carry between frames.
    u32 emittedTotal = 0;
};

struct FluidDrainDesc {
    u32 id = 0;
    bool enabled = true;
    FluidVolumeShape shape = FluidVolumeShape::Sphere;
    Math::Vec3 center{0.0f, 0.0f, 0.0f};
    Math::Vec3 halfExtents{1.0f, 1.0f, 1.0f};
    f32 radius = 1.0f;
    u32 removedTotal = 0;
};

struct FluidForceDesc {
    u32 id = 0;
    bool enabled = true;
    Math::Vec3 center{0.0f, 0.0f, 0.0f};
    f32 radius = 2.0f;
    Math::Vec3 direction{0.0f, -1.0f, 0.0f};  // Normalized internally.
    f32 strength = 5.0f;                       // Acceleration at center (m/s^2).
    f32 radialStrength = 0.0f;                 // > 0 pulls inward, < 0 pushes out.
};

// ---------------------------------------------------------------------------
// Domain boundary behaviour.
// ---------------------------------------------------------------------------
enum class FluidBoundaryMode : u8 {
    // Particles are clamped at the domain AABB (acts like an invisible tank).
    Collide = 0,
    // Particles outside the AABB are recycled (drains the domain edge).
    Open = 1,
    // Domain bounds are advisory only (no kill/containment).
    None = 2,
};

// AABB world bounds helper used by domains, emitters and drains.
struct FluidBounds {
    Math::Vec3 center{0.0f, 0.0f, 0.0f};
    Math::Vec3 halfExtents{1.0f, 1.0f, 1.0f};

    bool Contains(Math::Vec3 p) const {
        return std::abs(p.x - center.x) <= halfExtents.x &&
               std::abs(p.y - center.y) <= halfExtents.y &&
               std::abs(p.z - center.z) <= halfExtents.z;
    }
    Math::Vec3 Min() const { return center - halfExtents; }
    Math::Vec3 Max() const { return center + halfExtents; }
};

// ---------------------------------------------------------------------------
// Fluid simulation domain: one independently configurable fluid volume with
// its own particle pool, solver instance and emitter/drain/force sets.
// Generation safety is handled by the service; the domain owns simulation
// state, never the editor.
// ---------------------------------------------------------------------------
class FluidDomain {
public:
    static constexpr usize kMaxEmitters = 32;
    static constexpr usize kMaxDrains = 32;
    static constexpr usize kMaxForces = 32;

    FluidSimulationHandle handle;
    FluidSimulationConfig config;
    FluidMaterial material;
    FluidBoundaryMode boundaryMode = FluidBoundaryMode::Collide;
    FluidBounds bounds;
    FluidDomainState state = FluidDomainState::Idle;

    FluidParticlePool pool;
    std::vector<FluidEmitterDesc> emitters;
    std::vector<FluidDrainDesc> drains;
    std::vector<FluidForceDesc> forces;

    std::unique_ptr<IFluidSolver> solver;

    u64 simulationTick = 0;
    f64 simulatedTime = 0.0;
    u32 nextId = 1;
    FluidStatistics stats;
    u32 generation = 0;

    bool Contains(Math::Vec3 p) const { return bounds.Contains(p); }

    FluidStatistics& Statistics() { return stats; }
    const FluidStatistics& Statistics() const { return stats; }
};

}  // namespace Luma::Fluid