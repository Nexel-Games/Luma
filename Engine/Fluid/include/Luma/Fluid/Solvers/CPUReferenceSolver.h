#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Fluid/FluidDomain.h"
#include "Luma/Fluid/FluidSpatialGrid.h"
#include "Luma/Fluid/FluidTypes.h"
#include "Luma/Fluid/IFluidSolver.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

// Position Based Fluids (Macklin & Müller 2013) reference solver.
//
// Executes the complete iterative density-constraint solve on the CPU:
//   1. external forces  2. predict  3. build grid  4. neighbors
//   5. density  6. constraint  7. lambda  8. dp  9. apply  10. collisions
//   11. iterations  12. velocity reconstruction  13. viscosity/vorticity
//   14. commit state
//
// This solver is the numerical reference used to validate the GPU compute
// solver; it is also the fallback when no GPU compute context exists
// (headless tests, editor preview without a device).
class CPUReferenceSolver final : public IFluidSolver {
public:
    bool Initialize(const FluidSimulationConfig& config, const FluidMaterial& material) override;
    void Shutdown() override;
    void Reset() override;

    FluidSolverType Type() const override { return FluidSolverType::PositionBasedFluids; }
    bool IsGPUAccelerated() const override { return false; }

    void ScheduleSubstep(FluidDomain& domain, FluidComputeContext& context, f32 dt) override;
    FluidStatistics GetStatistics() const override;

    // -- diagnostics for tests --
    f32 RestDensitySolved() const { return m_restDensity; }
    u32 LastNeighborOverflow() const { return m_lastOverflow; }
    u32 LastGuardEvents() const { return m_guardEvents; }

private:
    void ApplyForces(FluidDomain& domain, f32 dt);
    void SolveDensityConstraints(FluidDomain& domain, f32 dt);
    void RebuildVelocities(FluidDomain& domain, f32 dt);
    void ApplyViscosityAndVorticity(FluidDomain& domain, f32 dt);
    void ResolveCollisions(FluidDomain& domain, f32 dt);

    FluidSimulationConfig m_config;
    FluidMaterial m_material;
    FluidSpatialGrid m_grid;
    f32 m_restDensity = 1000.0f;
    f32 m_cfmEpsilon = 1e-2f;
    f32 m_sCorr = 0.0f;
    FluidStatistics m_stats;
    u32 m_lastOverflow = 0;
    u32 m_guardEvents = 0;
    bool m_initialized = false;
};

}  // namespace Luma::Fluid