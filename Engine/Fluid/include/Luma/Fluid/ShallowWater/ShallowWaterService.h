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
namespace Luma::Spline {
struct SplineComponent;
}

namespace Luma {
struct LandscapeComponent;
}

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
    // River / lake spline guide (see ShallowWaterView::guide); empty = none.
    std::vector<Math::Vec2> guide;
    f32 matchSplineRate = 0.0f;
    f32 removeOutsideRate = 0.0f;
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
    // River start-up: it starts dry and its inflow is boosted until it holds
    // primeVolume (its channel filled to the spline), so the water runs from
    // the source to the end instead of collapsing from a pre-filled shape.
    f32 primeVolume = 0.0f;
    bool primed = true;
    // River mouth (its last point): where it feeds a lake it ends in.
    Math::Vec2 mouth{0.0f, 0.0f};
    Math::Vec2 mouthDir{1.0f, 0.0f};
    f32 mouthHalfWidth = 0.0f;
    f32 mouthFlow = 0.0f;  // m^3/s, 0 = not a river
};

// Grid of a body: the rectangle centred on `position`, or the spline's bounds
// (plus the river channel); cell size clamped to at most kMaxCellsPerSide
// cells per side.
inline constexpr u32 kShallowWaterMaxCellsPerSide = 1024;
// River / lake bodies take their shape from the actor's SplineComponent.
ShallowWaterGrid ShallowWaterGridFor(const FluidShallowWaterComponent& c, const Spline::SplineComponent* spline,
                                     const Math::Vec3& position);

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
std::vector<Math::Vec3> ShallowWaterSplinePolyline(const FluidShallowWaterComponent& c,
                                                   const Spline::SplineComponent* spline, const Math::Vec3& position);
// Hash of the shape inputs (spline, widths, depths, terrain use).
u64 ShallowWaterShapeKey(const FluidShallowWaterComponent& c, const Spline::SplineComponent* spline,
                         const Math::Vec3& position);
// A body simulates when enabled and, for a river / lake, once its water body
// was generated from a spline with enough points (2 for a river, 3 for a lake).
bool ShallowWaterBodyActive(const Scene& scene, Entity e, const FluidShallowWaterComponent& c);
// Scenes saved before splines were their own component: moves the body's
// old `splinePoints` into a SplineComponent on the same actor (generated).
void MigrateLegacyShallowWaterSplines(Scene& scene);

// ---- Landscape shaping (river / lake bodies with affectLandscape) ----
// The spline is attached to the landscape: inside a river channel the terrain
// takes the channel's cross-section under the spline (raising the spline
// raises the bed and banks, lowering it digs in); a lake's basin is cut inside
// its shoreline. Over bankFalloff the shaped terrain blends back into the
// original landscape. Heights are the landscape's raw u16 samples.
struct WaterLandscapeRect {
    u32 x0 = 0, z0 = 0, w = 0, h = 0;  // vertex rectangle (x0, z0 = first vertex)
    [[nodiscard]] usize Count() const { return static_cast<usize>(w) * h; }
};
// The landscape vertices a body shapes; false when it shapes none (no spline,
// off the landscape, or not a river / lake).
bool ShallowWaterLandscapeRect(const FluidShallowWaterComponent& c, const Spline::SplineComponent& spline,
                               const Math::Vec3& position, const LandscapeComponent& land,
                               const Math::Mat4& landscapeWorld, WaterLandscapeRect& rect);
// `heights` (rect.Count() raw samples, row-major): in = the original
// landscape, out = shaped by the body.
void ShapeLandscapeForWaterBody(const FluidShallowWaterComponent& c, const Spline::SplineComponent& spline,
                                const Math::Vec3& position, const LandscapeComponent& land,
                                const Math::Mat4& landscapeWorld, const WaterLandscapeRect& rect,
                                std::vector<u16>& heights);
// FluidShallowWaterComponent::landscapePatch <-> (landscape entity id, rect,
// original heights).
std::string EncodeWaterLandscapePatch(u32 landscapeId, const WaterLandscapeRect& rect, const std::vector<u16>& original);
bool DecodeWaterLandscapePatch(const std::string& patch, u32& landscapeId, WaterLandscapeRect& rect,
                               std::vector<u16>& original);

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
