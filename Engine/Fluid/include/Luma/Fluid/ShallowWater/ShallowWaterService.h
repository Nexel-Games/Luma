#pragma once

#include <string>
#include <vector>

#include "Luma/Fluid/ShallowWater/ShallowWaterSolver.h"
#include "Luma/Scene/Scene.h"

// Per-scene runtime of the Waterscape shallow-water regions
// (FluidShallowWaterComponent). The simulation itself runs on the GPU
// (renderer, shaders/waterscape/ShallowWaterStep.comp); this service prepares
// what the GPU needs (grid, bed with obstacles, initial state, sources, clock)
// and keeps the latest GPU read-back for gameplay and physics queries
// (buoyancy floats bodies on it and lets the current carry them).
namespace Luma::Fluid {

struct FluidShallowWaterComponent;

struct ShallowWaterRegion {
    Entity entity{};
    u64 identity = 0;   // stable per scene + entity
    u64 resetKey = 0;   // changes -> the GPU restarts from initialState
    u64 bedKey = 0;     // changes -> the GPU takes the new bed, keeps the water
    ShallowWaterGrid grid;
    ShallowWaterParams params;
    std::vector<f32> bed;                  // world bed heights, grid.Cells()
    std::vector<Math::Vec4> initialState;  // (h, hu, hv, foam)
    std::vector<ShallowWaterSource> sources;
    f32 time = 0.0f;                       // simulated seconds since reset
    std::string surfaceMaterial;
    f32 foamAmount = 1.0f;
    Math::Vec3 foamColor{0.95f, 0.97f, 1.0f};
    // Latest GPU state (a few frames old), valid when hasState.
    std::vector<Math::Vec4> state;
    bool hasState = false;
    f32 maxWaveSpeed = 0.0f;  // m/s over `state` (or the initial state)
    f32 volume = 0.0f;        // m^3
};

// Grid of a body: the rectangle centred on `position`, or the spline's bounds
// (plus the river channel); cell size clamped to at most kMaxCellsPerSide
// cells per side.
inline constexpr u32 kShallowWaterMaxCellsPerSide = 1024;
ShallowWaterGrid ShallowWaterGridFor(const FluidShallowWaterComponent& c, const Math::Vec3& position);

// Bed heights of a body: the landscape under it (followTerrain) or the floor
// (position.y, tilted by floorSlope), shaped by its spline (river channel /
// lake basin; cells outside the shape become high walls), raised by the
// static colliders (no Rigid Body, or not Dynamic) inside it. `key`
// (optional) receives ShallowWaterBedKey; `level` (optional) the initial
// water surface per cell (< -1e29 = no water).
void BuildShallowWaterBed(Scene& scene, Entity region, const FluidShallowWaterComponent& c,
                          const Math::Vec3& position, const ShallowWaterGrid& grid, std::vector<f32>& bed,
                          u64* key = nullptr, std::vector<f32>* level = nullptr);
// Hash of everything the bed depends on (cheap; rebuild when it changes).
u64 ShallowWaterBedKey(Scene& scene, Entity region, const FluidShallowWaterComponent& c,
                       const Math::Vec3& position, const ShallowWaterGrid& grid);
// World polyline of a river / lake spline (Catmull-Rom through the points,
// closed for lakes); empty for rectangles.
std::vector<Math::Vec3> ShallowWaterSplinePolyline(const FluidShallowWaterComponent& c, const Math::Vec3& position);
// Hash of the shape inputs (spline, widths, depths, terrain use).
u64 ShallowWaterShapeKey(const FluidShallowWaterComponent& c, const Math::Vec3& position);

class ShallowWaterService {
public:
    // Finds the regions, rebuilds beds / initial states when their inputs
    // changed, gathers sources, and advances each region's clock by `seconds`.
    void Sync(Scene& scene, f32 seconds);
    void Clear() { m_regions.clear(); }

    [[nodiscard]] bool Empty() const { return m_regions.empty(); }
    [[nodiscard]] const std::vector<ShallowWaterRegion>& Regions() const { return m_regions; }

    // GPU read-back of a region's state. Ignored when resetKey is stale.
    void SetReadback(u64 identity, u64 resetKey, const Math::Vec4* state, usize count);

    // Water surface height and velocity at world (x, z): true over wet water
    // inside a region (false outside the regions or over dry bed).
    bool Sample(f32 x, f32 z, f32& surfaceY, Math::Vec3& velocity) const;

private:
    std::vector<ShallowWaterRegion> m_regions;
};

}  // namespace Luma::Fluid
