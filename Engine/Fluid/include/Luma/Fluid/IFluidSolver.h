#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Fluid/FluidDomain.h"
#include "Luma/Fluid/FluidTypes.h"

namespace Luma::Fluid {

// Opaque GPU execution context supplied by the scene system / renderer when a
// solver is allowed to record compute dispatches for the current frame.
// nullptr members mean "no GPU context" — solvers must then no-op or fall
// back rather than crash (e.g. headless unit tests).
struct FluidComputeContext {
    void* device = nullptr;      // RHI device (VkDevice wrapped) — Phase 2+.
    void* commandBuffer = nullptr;  // RHI command buffer — Phase 2+.
    void* profiler = nullptr;    // Optional GPU profiler hook.
    f64 frameIndex = 0.0;
    bool allowCompute = false;   // False in headless/test contexts.
};

// Extensible solver interface. PositionBasedFluids is the only implemented
// solver today. SPH / FLIP / APIC can implement this interface without
// touching Waterscape; unfinished solvers must not be exposed by the service.
class IFluidSolver {
public:
    virtual ~IFluidSolver() = default;

    virtual bool Initialize(const FluidSimulationConfig& config, const FluidMaterial& material) = 0;
    virtual void Shutdown() = 0;
    virtual void Reset() = 0;

    virtual FluidSolverType Type() const = 0;
    virtual bool IsGPUAccelerated() const = 0;

    // Performs one simulation substep of `dt` seconds on `domain`.
    // - CPU solver executes synchronously.
    // - GPU solver records compute dispatches into context.commandBuffer
    //   (never synchronizes the whole graphics pipeline per dispatch).
    virtual void ScheduleSubstep(FluidDomain& domain, FluidComputeContext& context, f32 dt) = 0;

    // Solver-owned statistics (tick, timings, overflow); pool stats are merged
    // by the service.
    virtual FluidStatistics GetStatistics() const = 0;
};

// Factory: creates the solver instance for a solver type. Returns nullptr for
// unimplemented solver types so callers can reject them explicitly.
std::unique_ptr<IFluidSolver> CreateFluidSolver(FluidSolverType type);

}  // namespace Luma::Fluid