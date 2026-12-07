#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// Waterscape shallow-water equations (SWE): depth-averaged water on a bed
// heightfield - rivers, lakes, floods, flow around obstacles.
//
// Scheme (shared by this CPU reference and the GPU kernel
// shaders/waterscape/ShallowWaterStep.comp - keep them in step):
//  - cell-centred finite volumes, state (h, hu, hv) over a bed z;
//  - HLL Riemann fluxes with hydrostatic reconstruction (Audusse, Bouchut,
//    Bristeau, Klein & Perthame 2004): conserves mass and momentum, keeps a
//    lake at rest exactly at rest over any bed (well-balanced) and keeps the
//    depth non-negative across wet/dry fronts under the CFL limit;
//  - second order in space and time: MUSCL reconstruction of depth, surface
//    and velocities with the minmod limiter (first order at shorelines), the
//    centred bed source of the second-order hydrostatic scheme, and SSP-RK2
//    (Heun) time stepping - sharp waves, jumps and eddies instead of the
//    smeared flow of a first-order scheme;
//  - semi-implicit Manning bed friction;
//  - edges are walls (reflective) or open (zero-gradient outflow);
//  - sources: inflow boxes (volume + momentum), drains, and movers (bodies
//    that drag the water under them towards their velocity).
namespace Luma::Fluid {

struct ShallowWaterGrid {
    u32 nx = 0, nz = 0;
    f32 cellSize = 0.25f;  // m
    Math::Vec2 origin{};   // world xz of the centre of cell (0, 0)
    [[nodiscard]] usize Cells() const { return static_cast<usize>(nx) * nz; }
    [[nodiscard]] usize Index(u32 i, u32 j) const { return static_cast<usize>(j) * nx + i; }
};

enum ShallowWaterEdge : u32 {
    kShallowEdgePosX = 1u,
    kShallowEdgeNegX = 2u,
    kShallowEdgePosZ = 4u,
    kShallowEdgeNegZ = 8u,
};

// An inflow or drain: a box in the xz plane, oriented by `axis` (the world
// xz direction of its local X; halfExtents.x along it, .y across it).
struct ShallowWaterSource {
    Math::Vec2 centre{};
    Math::Vec2 halfExtents{0.5f, 0.5f};
    Math::Vec2 axis{1.0f, 0.0f};
    f32 rate = 1.0f;          // inflow: m^3/s; drain: 1/s removal rate of the depth
    Math::Vec2 velocity{};    // inflow velocity (m/s)
    bool drain = false;
};

struct ShallowWaterMover {
    Math::Vec2 centre{};
    f32 radius = 0.5f;
    Math::Vec2 velocity{};
    f32 immersion = 0.0f;     // 0..1
};

struct ShallowWaterParams {
    f32 gravity = 9.81f;
    f32 manning = 0.02f;      // bed roughness n (s m^-1/3)
    f32 maxSpeed = 25.0f;     // m/s safety clamp
    u32 openEdges = 0;        // ShallowWaterEdge bits
};

class ShallowWaterSolver {
public:
    static constexpr f32 kDryDepth = 1e-4f;      // m: below this a cell is dry
    static constexpr f32 kVelocityDepth = 1e-3f; // m: velocities of thinner water are zero
    static constexpr f32 kCourant = 0.3f;

    // bed: world heights (Cells()). state: (h, hu, hv) per cell (Cells(), may
    // be empty = dry).
    void Reset(const ShallowWaterGrid& grid, std::vector<f32> bed, std::vector<Math::Vec3> state = {});
    void SetBed(std::vector<f32> bed);

    // Largest stable step (s) for the current state.
    [[nodiscard]] f32 MaxStableStep(const ShallowWaterParams& params) const;
    // One explicit step of `dt` (caller keeps dt <= MaxStableStep).
    void Step(f32 dt, const ShallowWaterParams& params, const std::vector<ShallowWaterSource>& sources = {},
              const std::vector<ShallowWaterMover>& movers = {});
    // Advances `seconds` in stable substeps (at most maxSubsteps; returns the
    // number taken).
    u32 Advance(f32 seconds, const ShallowWaterParams& params, const std::vector<ShallowWaterSource>& sources = {},
                const std::vector<ShallowWaterMover>& movers = {}, u32 maxSubsteps = 256);

    [[nodiscard]] const ShallowWaterGrid& Grid() const { return m_grid; }
    [[nodiscard]] const std::vector<Math::Vec3>& State() const { return m_state; }
    [[nodiscard]] const std::vector<f32>& Bed() const { return m_bed; }
    [[nodiscard]] f32 Depth(u32 i, u32 j) const { return m_state[m_grid.Index(i, j)].x; }
    [[nodiscard]] Math::Vec2 Velocity(u32 i, u32 j) const;
    [[nodiscard]] f32 Volume() const;  // m^3

private:
    ShallowWaterGrid m_grid;
    std::vector<f32> m_bed;
    // out = in + dt L(in), friction included (one RK stage).
    void Evaluate(const std::vector<Math::Vec3>& in, std::vector<Math::Vec3>& out, f32 dt,
                  const ShallowWaterParams& params) const;
    std::vector<Math::Vec3> m_state, m_next, m_stage;
};

// Cells a source covers: those whose centre lies in its box, or the cell
// nearest its centre when the box holds none (nearestFallback). The GPU solver
// applies the same rule, so the volume added is exactly rate x time.
void ShallowWaterSourceCells(const ShallowWaterGrid& grid, const ShallowWaterSource& source,
                             std::vector<u32>& cells, bool* nearestFallback = nullptr);

// Largest |u| + sqrt(g h) over a state (CFL estimate).
f32 ShallowWaterMaxWaveSpeed(const Math::Vec4* state, usize cells, f32 gravity = 9.81f);

}  // namespace Luma::Fluid
