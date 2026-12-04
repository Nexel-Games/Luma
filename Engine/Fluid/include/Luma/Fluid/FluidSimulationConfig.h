#pragma once

#include <algorithm>
#include <cmath>

#include "Luma/Core/Types.h"
#include "Luma/Fluid/FluidTypes.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

// Solver + domain configuration. Values here are provisional initialization
// parameters; particle spacing, smoothing radius and mass must be validated
// together (see FluidSimulationConfig::Validate).
struct FluidSimulationConfig {
    FluidSolverType solver = FluidSolverType::PositionBasedFluids;

    u32 maxParticles = 131072;
    u32 solverIterations = 4;
    u32 substeps = 2;

    f32 fixedTimeStep = 1.0f / 60.0f;

    f32 particleRadius = 0.05f;
    f32 particleSpacing = 0.1f;
    f32 smoothingRadius = 0.2f;

    f32 restDensity = 1000.0f;
    f32 viscosityStrength = 0.02f;
    f32 surfaceTensionStrength = 0.0f;
    f32 vorticityStrength = 0.0f;

    bool enableGravity = true;
    bool enableCollision = true;
    bool enableBuoyancy = false;
    bool enableTwoWayCoupling = false;

    // Initial particle mass. Derived from rest density and spacing when <= 0:
    // m = restDensity * spacing^3 keeps a packed lattice at rest density.
    f32 particleMass = -1.0f;

    // Domain behaviour
    Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    f32 maxVelocity = 50.0f;        // Hard clamp; keeps collision sweeps safe.
    u32 maxNeighborsPerParticle = 48;
    f32 collisionFriction = 0.05f;
    f32 collisionRestitution = 0.0f;
    f32 boundaryPadding = 0.0f;     // Extra distance kept from AABB bounds.

    // CPU reference solver safety limits (also mirrored on the GPU solver).
    static constexpr f32 kMinSmoothingRadius = 0.02f;
    static constexpr f32 kMaxSmoothingRadius = 2.0f;
    static constexpr u32 kMaxSolverIterations = 32;
    static constexpr u32 kMaxSubsteps = 8;

    f32 EffectiveMass() const {
        if (particleMass > 0.0f) return particleMass;
        return restDensity * particleSpacing * particleSpacing * particleSpacing;
    }

    void Sanitize() {
        maxParticles = std::clamp<u32>(maxParticles, 1024u, 1u << 20);
        solverIterations = std::clamp<u32>(solverIterations, 1u, kMaxSolverIterations);
        substeps = std::clamp<u32>(substeps, 1u, kMaxSubsteps);
        fixedTimeStep = std::clamp(fixedTimeStep, 1.0f / 240.0f, 1.0f / 15.0f);
        smoothingRadius = std::clamp(smoothingRadius, kMinSmoothingRadius, kMaxSmoothingRadius);
        particleRadius = std::clamp(particleRadius, smoothingRadius * 0.25f, smoothingRadius);
        particleSpacing = std::clamp(particleSpacing, particleRadius, smoothingRadius);
        restDensity = std::max(restDensity, 1.0f);
        viscosityStrength = std::clamp(viscosityStrength, 0.0f, 1.0f);
        surfaceTensionStrength = std::clamp(surfaceTensionStrength, 0.0f, 4.0f);
        vorticityStrength = std::clamp(vorticityStrength, 0.0f, 4.0f);
        maxVelocity = std::clamp(maxVelocity, 1.0f, 500.0f);
        maxNeighborsPerParticle = std::clamp<u32>(maxNeighborsPerParticle, 8u, 256u);
        collisionFriction = std::clamp(collisionFriction, 0.0f, 1.0f);
        collisionRestitution = std::clamp(collisionRestitution, 0.0f, 1.0f);
        boundaryPadding = std::max(boundaryPadding, 0.0f);
        if (std::isnan(gravity.x) || std::isnan(gravity.y) || std::isnan(gravity.z)) {
            gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
        }
    }

    // Returns false when the configuration is numerically unsafe (e.g. NaN
    // inputs, degenerate smoothing radius/spacing pair).
    bool Validate() const {
        if (!std::isfinite(smoothingRadius) || !std::isfinite(particleRadius) ||
            !std::isfinite(particleSpacing) || !std::isfinite(restDensity)) {
            return false;
        }
        if (smoothingRadius < kMinSmoothingRadius || smoothingRadius > kMaxSmoothingRadius)
            return false;
        if (particleRadius <= 0.0f || particleRadius > smoothingRadius) return false;
        if (particleSpacing <= 0.0f || particleSpacing > smoothingRadius) return false;
        if (maxParticles == 0 || solverIterations == 0 || substeps == 0) return false;
        return true;
    }
};

// ---------------------------------------------------------------------------
// Quality presets (starting configurations for benchmarking, not guaranteed
// hardware performance levels).
// ---------------------------------------------------------------------------
enum class FluidQualityPreset : u8 {
    Low = 0,
    Medium = 1,
    High = 2,
    Ultra = 3,
    Custom = 4,
};

struct FluidPresetValues {
    u32 maxParticles;
    u32 solverIterations;
    u32 substeps;
    f32 simulationHz;
    f32 surfaceResolutionScale;  // 0.5 = half-res surface reconstruction.
    bool vorticityEnabled;
};

inline FluidPresetValues PresetValues(FluidQualityPreset preset) {
    switch (preset) {
        case FluidQualityPreset::Low:
            return {16384, 3, 1, 30.0f, 0.5f, false};
        case FluidQualityPreset::Medium:
            return {65536, 4, 2, 30.0f, 0.5f, false};
        case FluidQualityPreset::Ultra:
            return {262144, 8, 3, 60.0f, 1.0f, true};
        case FluidQualityPreset::High:
        default:
            return {131072, 6, 2, 60.0f, 0.75f, true};
    }
}

// Applies a preset onto a config (leaves physical properties intact).
inline void ApplyQualityPreset(FluidSimulationConfig& config, FluidQualityPreset preset) {
    const FluidPresetValues v = PresetValues(preset);
    config.maxParticles = v.maxParticles;
    config.solverIterations = v.solverIterations;
    config.substeps = v.substeps;
    config.vorticityStrength = v.vorticityEnabled ? std::max(config.vorticityStrength, 0.05f) : 0.0f;
}

}  // namespace Luma::Fluid