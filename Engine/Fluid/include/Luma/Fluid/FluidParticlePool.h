#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Fluid/FluidTypes.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

// GPU-friendly structure-of-arrays particle storage.
//
// Frequently accessed simulation data (position / velocity / density /
// lambda) is separated from optional rendering & gameplay data. No actor,
// entity, component, rigid body or draw call exists per particle.
struct FluidParticlePool {
    // --- Core simulation data (uploaded to GPU storage buffers) ---
    std::vector<Math::Vec3> position;   // Current position.
    std::vector<Math::Vec3> prevPosition;
    std::vector<Math::Vec3> predictedPosition;
    std::vector<Math::Vec3> velocity;
    std::vector<f32> density;           // rho_i from last solve.
    std::vector<f32> lambda;            // Density constraint multiplier (C_i / sum).
    std::vector<f32> invMass;

    // --- Classification & metadata ---
    std::vector<u32> id;                // Stable identifier where required.
    std::vector<u16> materialId;
    std::vector<u16> domainId;
    std::vector<u32> flags;

    // --- Optional secondary data ---
    std::vector<f32> age;               // Seconds since spawn.
    std::vector<f32> vorticity;         // |omega| magnitude for rendering.

    u32 activeCount = 0;
    u32 capacity = 0;

    // Particle state flags.
    static constexpr u32 kFlagActive = 1u << 0;
    static constexpr u32 kFlagSleeping = 1u << 1;
    static constexpr u32 kFlagCollided = 1u << 2;

    void Reset(u32 cap);
    void ClearParticles();

    // Adds one particle; returns its index or -1 at capacity.
    i32 Add(Math::Vec3 pos, Math::Vec3 vel, f32 mass, u16 matId, u16 domId, u32 idValue);

    // Keeps the [0, activeCount) prefix alive; caller compacts via SwapErase
    // pattern during drain/emission.
    void SwapErase(u32 index);
};

}  // namespace Luma::Fluid