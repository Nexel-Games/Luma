#pragma once

#include <cstdint>

#include "Luma/Core/Types.h"

namespace Luma::Fluid {

// ---------------------------------------------------------------------------
// Waterscape simulation modes (mirrors the WaterBodyComponent::simulationMode
// contract so engine systems and editor UI share one vocabulary).
// ---------------------------------------------------------------------------
enum class FluidSimulationMode : u8 {
    // Existing optimized surface-based water (flat plane + Gerstner waves).
    Surface = 0,
    // Fully volumetric particle-based water; the conventional surface plane is
    // disabled and the visible surface comes from simulated particles.
    ParticleFluid = 1,
    // Efficient surface water for the bulk volume with localized particle
    // simulation for physical interactions.
    Hybrid = 2,
};

// Solver backends. Only PBF is implemented and selectable today. The interface
// exists so SPH/FLIP/APIC solvers can be added without redesigning Waterscape,
// but unfinished solvers are deliberately NOT enumerable in the editor.
enum class FluidSolverType : u8 {
    PositionBasedFluids = 0,
};

// Surface reconstruction backend used for rendering.
enum class FluidSurfaceMethod : u8 {
    ScreenSpace = 0,
    WorldSpaceMesh = 1,
    DebugParticles = 2,
};

enum class FluidDomainState : u8 {
    Idle = 0,
    Running = 1,
    Paused = 2,
    Stalled = 3,  // Capacity/pressure exhaustion reported to the editor & XGraph.
};

// Generation-safe handle into the fluid simulation service. A destroyed
// simulation invalidates the index's generation so stale actor/component/
// XGraph references can never access retired state.
struct FluidSimulationHandle {
    static constexpr u32 kInvalidIndex = 0xFFFFFFFFu;

    u32 index = kInvalidIndex;
    u32 generation = 0;

    bool Valid() const { return index != kInvalidIndex; }
    bool operator==(const FluidSimulationHandle&) const = default;
};

struct FluidStatistics {
    u32 activeParticles = 0;
    u32 inactiveParticles = 0;
    u32 capacity = 0;
    u32 overflowEvents = 0;      // Emitter attempts rejected at full capacity.
    u32 emittedThisFrame = 0;
    u32 drainedThisFrame = 0;
    u32 neighborCellOverflow = 0;  // Per-frame max neighborhood-cell overflows.
    u32 solverIterations = 0;
    u32 substeps = 0;
    u64 simulationTick = 0;
    f32 maxVelocity = 0.0f;      // Guarded against NaN/Inf when sampled.
    f32 maxDensityError = 0.0f;  // |rho_i / rho0 - 1| worst-case this frame.
    f32 lastSolveMs = 0.0f;      // CPU-side measured solve time (ms).
};

}  // namespace Luma::Fluid