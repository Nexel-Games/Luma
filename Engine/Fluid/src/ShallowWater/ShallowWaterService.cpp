#include "Luma/Fluid/ShallowWater/ShallowWaterService.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <unordered_map>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Scene/Components.h"
#include "Luma/Spline/Spline.h"
#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainIO.h"

namespace Luma::Fluid {
namespace {

struct Hasher {
    u64 value = 1469598103934665603ull;
    void Bytes(const void* data, usize size) {
        const auto* p = static_cast<const u8*>(data);
        for (usize i = 0; i < size; ++i) {
            value ^= p[i];
            value *= 1099511628211ull;
        }
    }
    void F(f32 v) { Bytes(&v, sizeof(v)); }
    void V3(const Math::Vec3& v) { F(v.x); F(v.y); F(v.z); }
    void U(u64 v) { Bytes(&v, sizeof(v)); }
};

f32 FloorAt(const FluidShallowWaterComponent& c, const Math::Vec3& position, f32 x, f32 z) {
    return position.y + c.floorSlope.x * (x - position.x) + c.floorSlope.y * (z - position.z);
}

bool IsStaticSolid(const entt::registry& reg, Entity e) {
    const auto* body = reg.try_get<const RigidBodyComponent>(e);
    return !body || body->motionType != BodyMotionType::Dynamic;
}

// A local direction turned by the transform's rotation (not scaled).
Math::Vec3 RotateByTransform(const TransformComponent& tf, const Math::Vec3& v) {
    const Math::Mat4 m = tf.Matrix();
    Math::Vec3 out{};
    for (int c = 0; c < 3; ++c) {
        Math::Vec3 axis{m.m[c * 4 + 0], m.m[c * 4 + 1], m.m[c * 4 + 2]};
        const f32 len = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
        if (len > 1e-8f) axis = axis * (1.0f / len);
        const f32 k = c == 0 ? v.x : c == 1 ? v.y : v.z;
        out = out + axis * k;
    }
    return out;
}

// The xz footprint of a source / drain box: moved, scaled and turned by its
// transform. At least ~one cell, so it always covers water.
ShallowWaterSource SourceBox(const TransformComponent& tf, const Math::Vec3& half, f32 dx) {
    ShallowWaterSource s;
    s.centre = {tf.position.x, tf.position.z};
    Math::Vec3 ax = RotateByTransform(tf, {1.0f, 0.0f, 0.0f});
    f32 len = std::sqrt(ax.x * ax.x + ax.z * ax.z);
    if (len < 1e-3f) {  // X points up or down: orient by the local Z instead
        const Math::Vec3 az = RotateByTransform(tf, {0.0f, 0.0f, 1.0f});
        ax = {az.z, 0.0f, -az.x};
        len = std::sqrt(ax.x * ax.x + ax.z * ax.z);
    }
    s.axis = len > 1e-6f ? Math::Vec2{ax.x / len, ax.z / len} : Math::Vec2{1.0f, 0.0f};
    s.halfExtents = {std::max(half.x * std::abs(tf.scale.x), 0.71f * dx),
                     std::max(half.z * std::abs(tf.scale.z), 0.71f * dx)};
    return s;
}

const std::vector<Math::Vec3>& PointsOf(const Spline::SplineComponent* spline) {
    static const std::vector<Math::Vec3> kNone;
    return spline ? spline->points : kNone;
}

ShallowWaterShape ShapeOf(const FluidShallowWaterComponent& c, const Spline::SplineComponent* spline) {
    const auto shape = static_cast<ShallowWaterShape>(c.shape);
    if (shape == ShallowWaterShape::River && PointsOf(spline).size() >= 2) return shape;
    if (shape == ShallowWaterShape::Lake && PointsOf(spline).size() >= 3) return shape;
    return ShallowWaterShape::Rectangle;
}

// World polyline through the spline points (Catmull-Rom), closed for lakes.
std::vector<Math::Vec3> SplinePolyline(const Spline::SplineComponent* spline, const Math::Vec3& position,
                                       bool closed) {
    return Spline::SplineTessellate(PointsOf(spline), position, closed, 12);
}

// ---- Connected water bodies ----
// Generated lakes of the scene (world shoreline polygons, xz), other than
// `except`.
struct LakeShape {
    Entity entity{};
    std::vector<Math::Vec2> poly;
};

std::vector<LakeShape> GatherLakes(Scene& scene, Entity except) {
    std::vector<LakeShape> out;
    auto& reg = scene.Registry();
    for (auto [e, tf, c] : reg.view<const TransformComponent, const FluidShallowWaterComponent>().each()) {
        if (e == except || !c.enabled || !c.generated || c.shape != static_cast<u32>(ShallowWaterShape::Lake)) continue;
        const auto* spline = reg.try_get<const Spline::SplineComponent>(e);
        if (!spline || spline->points.size() < 3) continue;
        LakeShape lake;
        lake.entity = e;
        for (const Math::Vec3& p : SplinePolyline(spline, tf.position, true)) lake.poly.push_back({p.x, p.z});
        out.push_back(std::move(lake));
    }
    return out;
}

bool InsidePolygon(const std::vector<Math::Vec2>& poly, f32 x, f32 z) {
    bool inside = false;  // even-odd rule
    for (usize s = 0, t = poly.size() - 1; s < poly.size(); t = s++) {
        const Math::Vec2& a = poly[s];
        const Math::Vec2& b = poly[t];
        if ((a.y > z) != (b.y > z) && x < (b.x - a.x) * (z - a.y) / (b.y - a.y) + a.x) inside = !inside;
    }
    return inside;
}

// Sea level of an enabled ocean (false = none).
bool SeaLevel(Scene& scene, f32& level) {
    for (auto [e, tf, ocean] : scene.Registry().view<const TransformComponent, const FluidOceanComponent>().each()) {
        if (!ocean.enabled) continue;
        level = tf.position.y;
        return true;
    }
    return false;
}

// Decoded landscapes (cached per entity by revision: decoding is not free).
struct LandscapeSampler {
    std::shared_ptr<const Terrain::TerrainData> terrain;
    Math::Mat4 localFromWorld, worldFromLocal;
    f32 halfX = 0.0f, halfZ = 0.0f;
};

Math::Vec3 TransformPoint(const Math::Mat4& m, const Math::Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

std::vector<LandscapeSampler> GatherLandscapes(Scene& scene, Hasher* key) {
    struct Cached {
        u64 revision = 0;
        usize dataSize = 0;
        std::shared_ptr<const Terrain::TerrainData> terrain;
    };
    static std::unordered_map<u64, Cached> cache;  // (scene, entity) -> decoded heights
    std::vector<LandscapeSampler> out;
    auto& reg = scene.Registry();
    for (auto [e, land, tf] : reg.view<const LandscapeComponent, const TransformComponent>().each()) {
        const u64 id = (static_cast<u64>(reinterpret_cast<uintptr_t>(&scene)) << 20) ^ static_cast<u64>(entt::to_integral(e));
        Cached& entry = cache[id];
        if (!entry.terrain || entry.revision != land.revision || entry.dataSize != land.heightData.size()) {
            const Terrain::TerrainConfig config{land.sectionSize, land.componentsX, land.componentsY, land.quadSize,
                                                land.heightScale};
            const usize count = static_cast<usize>(config.VertsX()) * config.VertsY();
            auto heights = Terrain::TerrainIO::DecodeHeights(land.heightData, count);
            auto terrain = std::make_shared<Terrain::TerrainData>(config);
            // (TerrainData::Adopt needs weight layers; set the heights directly.)
            if (heights)
                for (u32 y = 0; y < config.VertsY(); ++y)
                    for (u32 x = 0; x < config.VertsX(); ++x)
                        terrain->SetRawHeight(x, y, (*heights)[static_cast<usize>(y) * config.VertsX() + x]);
            entry = {land.revision, land.heightData.size(), heights ? std::move(terrain) : nullptr};
        }
        if (!entry.terrain) continue;
        LandscapeSampler sampler;
        sampler.terrain = entry.terrain;
        sampler.worldFromLocal = tf.Matrix();
        sampler.localFromWorld = Math::Inverse(sampler.worldFromLocal);
        sampler.halfX = entry.terrain->Config().ExtentX() * 0.5f;
        sampler.halfZ = entry.terrain->Config().ExtentY() * 0.5f;
        if (key) {
            key->U(id); key->U(land.revision); key->U(land.heightData.size());
            key->V3(tf.position); key->V3(tf.rotationEuler); key->V3(tf.scale);
        }
        out.push_back(std::move(sampler));
    }
    return out;
}

bool TerrainHeight(const std::vector<LandscapeSampler>& landscapes, f32 x, f32 z, f32& y) {
    bool found = false;
    for (const LandscapeSampler& l : landscapes) {
        const Math::Vec3 local = TransformPoint(l.localFromWorld, {x, 0.0f, z});
        if (local.x < -l.halfX || local.x > l.halfX || local.z < -l.halfZ || local.z > l.halfZ) continue;
        const f32 h = TransformPoint(l.worldFromLocal, {local.x, l.terrain->SampleWorldHeight(local.x, local.z), local.z}).y;
        y = found ? std::max(y, h) : h;
        found = true;
    }
    return found;
}

}  // namespace

ShallowWaterGrid ShallowWaterGridFor(const FluidShallowWaterComponent& c, const Spline::SplineComponent* spline,
                                      const Math::Vec3& position) {
    ShallowWaterGrid grid;
    // Extent: the rectangle, or the spline's bounds plus the channel / a margin.
    f32 cx = position.x, cz = position.z, sx = std::max(c.size.x, 0.5f), sz = std::max(c.size.y, 0.5f);
    const ShallowWaterShape shape = ShapeOf(c, spline);
    if (shape != ShallowWaterShape::Rectangle) {
        const std::vector<Math::Vec3> poly = SplinePolyline(spline, position, shape == ShallowWaterShape::Lake);
        f32 x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
        for (const Math::Vec3& p : poly) {
            x0 = std::min(x0, p.x); x1 = std::max(x1, p.x);
            z0 = std::min(z0, p.z); z1 = std::max(z1, p.z);
        }
        // A body cut into the landscape also simulates its banks (water can
        // spill onto them) out to the bank falloff.
        const f32 banks = (c.affectLandscape && c.generated) ? std::min(std::max(c.bankFalloff, 0.0f), 8.0f) : 0.0f;
        const f32 pad = (shape == ShallowWaterShape::River ? 0.5f * std::max(c.width, 0.2f) : 0.0f) + banks +
                        2.0f * std::max(c.cellSize, 0.02f);
        cx = 0.5f * (x0 + x1);
        cz = 0.5f * (z0 + z1);
        sx = std::max(x1 - x0 + 2.0f * pad, 0.5f);
        sz = std::max(z1 - z0 + 2.0f * pad, 0.5f);
    }
    f32 dx = std::max(c.cellSize, 0.02f);
    dx = std::max({dx, sx / kShallowWaterMaxCellsPerSide, sz / kShallowWaterMaxCellsPerSide});
    grid.cellSize = dx;
    grid.nx = std::clamp(static_cast<u32>(std::lround(sx / dx)), 2u, kShallowWaterMaxCellsPerSide);
    grid.nz = std::clamp(static_cast<u32>(std::lround(sz / dx)), 2u, kShallowWaterMaxCellsPerSide);
    grid.origin = {cx - 0.5f * (grid.nx - 1) * dx, cz - 0.5f * (grid.nz - 1) * dx};
    return grid;
}

std::vector<Math::Vec3> ShallowWaterSplinePolyline(const FluidShallowWaterComponent& c,
                                                   const Spline::SplineComponent* spline, const Math::Vec3& position) {
    const ShallowWaterShape shape = ShapeOf(c, spline);
    if (shape == ShallowWaterShape::Rectangle) return {};
    std::vector<Math::Vec3> poly = SplinePolyline(spline, position, shape == ShallowWaterShape::Lake);
    if (shape == ShallowWaterShape::Lake && !poly.empty()) poly.push_back(poly.front());
    return poly;
}

u64 ShallowWaterShapeKey(const FluidShallowWaterComponent& c, const Spline::SplineComponent* spline,
                         const Math::Vec3& position) {
    Hasher h;
    h.U(static_cast<u64>(ShapeOf(c, spline)));
    h.V3(position);
    for (const Math::Vec3& p : PointsOf(spline)) h.V3(p);
    h.F(c.width); h.F(c.depth); h.F(c.shoreWidth); h.F(c.initialDepth);
    h.F(c.floorSlope.x); h.F(c.floorSlope.y);
    h.U(c.followTerrain ? 1u : 0u);
    h.U((c.affectLandscape && c.generated) ? 1u : 0u);
    return h.value;
}

u64 ShallowWaterBedKey(Scene& scene, Entity region, const FluidShallowWaterComponent& c,
                       const Math::Vec3& position, const ShallowWaterGrid& grid) {
    const auto* spline = scene.Registry().try_get<const Spline::SplineComponent>(region);
    // Everything the bed depends on, cheap to evaluate every frame: the shape,
    // the grid, the landscapes (by revision) and the static colliders.
    auto& reg = scene.Registry();
    Hasher h;
    h.U(ShallowWaterShapeKey(c, spline, position));
    h.U(grid.nx); h.U(grid.nz); h.F(grid.cellSize); h.F(grid.origin.x); h.F(grid.origin.y);
    h.U(c.collidersShapeBed ? 1u : 0u);
    if (c.shape == static_cast<u32>(ShallowWaterShape::River)) {
        // A river ends in the lakes / ocean it reaches (its sink cells).
        for (auto [e, tf, other] : reg.view<const TransformComponent, const FluidShallowWaterComponent>().each()) {
            if (e == region || other.shape != static_cast<u32>(ShallowWaterShape::Lake)) continue;
            h.U(ShallowWaterShapeKey(other, reg.try_get<const Spline::SplineComponent>(e), tf.position));
            h.U(other.generated ? 1u : 0u);
        }
        f32 sea = 0.0f;
        if (SeaLevel(scene, sea)) h.F(sea);
    }
    if (c.followTerrain) GatherLandscapes(scene, &h);
    if (!c.collidersShapeBed) return h.value;
    for (auto [e, tf, box] : reg.view<const TransformComponent, const BoxColliderComponent>().each()) {
        if (e == region || box.isTrigger || !IsStaticSolid(reg, e)) continue;
        h.U(static_cast<u64>(entt::to_integral(e)));
        h.V3(tf.position); h.V3(tf.rotationEuler); h.V3(tf.scale); h.V3(box.halfExtents);
    }
    for (auto [e, tf, sphere] : reg.view<const TransformComponent, const SphereColliderComponent>().each()) {
        if (e == region || sphere.isTrigger || !IsStaticSolid(reg, e)) continue;
        h.U(static_cast<u64>(entt::to_integral(e)));
        h.V3(tf.position); h.V3(tf.scale); h.F(sphere.radius);
    }
    for (auto [e, tf, cap] : reg.view<const TransformComponent, const CapsuleColliderComponent>().each()) {
        if (e == region || cap.isTrigger || !IsStaticSolid(reg, e)) continue;
        h.U(static_cast<u64>(entt::to_integral(e)));
        h.V3(tf.position); h.V3(tf.rotationEuler); h.V3(tf.scale); h.F(cap.radius); h.F(cap.halfHeight);
    }
    return h.value;
}

void BuildShallowWaterBed(Scene& scene, Entity region, const FluidShallowWaterComponent& c,
                          const Math::Vec3& position, const ShallowWaterGrid& grid, std::vector<f32>& bed,
                          u64* key, std::vector<f32>* level) {
    auto& reg = scene.Registry();
    const auto* spline = reg.try_get<const Spline::SplineComponent>(region);
    const usize cells = grid.Cells();
    bed.resize(cells);
    constexpr f32 kNoWater = -1e30f;  // no NaN: the build may use fast floating point
    std::vector<f32> fill(cells, kNoWater);   // initial water surface per cell
    std::vector<u8> wall(cells, 0);           // outside the body's shape
    Hasher h;
    h.U(ShallowWaterShapeKey(c, spline, position));
    h.U(grid.nx); h.U(grid.nz); h.F(grid.cellSize); h.F(grid.origin.x); h.F(grid.origin.y);
    h.U(c.collidersShapeBed ? 1u : 0u);
    const std::vector<LandscapeSampler> landscapes =
        c.followTerrain ? GatherLandscapes(scene, &h) : std::vector<LandscapeSampler>{};
    const f32 dx = grid.cellSize;
    auto cellX = [&](u32 i) { return grid.origin.x + i * dx; };
    auto cellZ = [&](u32 j) { return grid.origin.y + j * dx; };

    // Ground: the landscape where it covers the cell, else the floor.
    std::vector<f32> ground(cells);
    std::vector<u8> onTerrain(cells, 0);
    for (u32 j = 0; j < grid.nz; ++j)
        for (u32 i = 0; i < grid.nx; ++i) {
            const usize k = grid.Index(i, j);
            f32 y = 0.0f;
            if (!landscapes.empty() && TerrainHeight(landscapes, cellX(i), cellZ(j), y)) {
                ground[k] = y;
                onTerrain[k] = 1;
            } else {
                ground[k] = FloorAt(c, position, cellX(i), cellZ(j));
            }
        }

    // Distance (xz) from each cell to the polyline within `reach`, with the
    // polyline height at the nearest point. Rasterised per segment.
    auto distances = [&](const std::vector<Math::Vec3>& poly, bool closed, f32 reach, std::vector<f32>& dist,
                         std::vector<f32>* height) {
        dist.assign(cells, 1e30f);
        if (height) height->assign(cells, 0.0f);
        const usize segs = closed ? poly.size() : poly.size() - 1;
        for (usize s = 0; s < segs; ++s) {
            const Math::Vec3 a = poly[s], b = poly[(s + 1) % poly.size()];
            const i32 i0 = std::max(0, static_cast<i32>(std::floor((std::min(a.x, b.x) - reach - grid.origin.x) / dx)));
            const i32 i1 = std::min(static_cast<i32>(grid.nx) - 1,
                                    static_cast<i32>(std::ceil((std::max(a.x, b.x) + reach - grid.origin.x) / dx)));
            const i32 j0 = std::max(0, static_cast<i32>(std::floor((std::min(a.z, b.z) - reach - grid.origin.y) / dx)));
            const i32 j1 = std::min(static_cast<i32>(grid.nz) - 1,
                                    static_cast<i32>(std::ceil((std::max(a.z, b.z) + reach - grid.origin.y) / dx)));
            const f32 ex = b.x - a.x, ez = b.z - a.z, len2 = ex * ex + ez * ez;
            for (i32 j = j0; j <= j1; ++j)
                for (i32 i = i0; i <= i1; ++i) {
                    const f32 px = cellX(static_cast<u32>(i)) - a.x, pz = cellZ(static_cast<u32>(j)) - a.z;
                    const f32 t = len2 > 1e-12f ? std::clamp((px * ex + pz * ez) / len2, 0.0f, 1.0f) : 0.0f;
                    const f32 qx = px - t * ex, qz = pz - t * ez;
                    const f32 d = std::sqrt(qx * qx + qz * qz);
                    const usize k = grid.Index(static_cast<u32>(i), static_cast<u32>(j));
                    if (d < dist[k]) {
                        dist[k] = d;
                        if (height) (*height)[k] = a.y + t * (b.y - a.y);
                    }
                }
        }
    };

    const ShallowWaterShape shape = ShapeOf(c, spline);
    const bool shapesLandscape = c.affectLandscape && c.generated;
    const f32 depth = std::max(c.depth, 0.0f);
    if (shape == ShallowWaterShape::River) {
        // Channel: parabolic cross-section under the spline (the surface).
        const std::vector<Math::Vec3> poly = SplinePolyline(spline, position, false);
        const f32 hw = 0.5f * std::max(c.width, 0.2f);
        std::vector<f32> dist, surface;
        distances(poly, false, hw + dx, dist, &surface);
        for (usize k = 0; k < cells; ++k) {
            if (dist[k] > hw) {
                // A river cut into the landscape has real banks: outside the
                // channel the water meets the terrain itself (it can spill
                // over, as real water does); elsewhere invisible walls hold it.
                if (shapesLandscape && onTerrain[k]) bed[k] = ground[k];
                else wall[k] = 1;
                continue;
            }
            const f32 q = dist[k] / hw;
            const f32 channel = surface[k] - depth * (1.0f - q * q);
            // A body that shapes the landscape already cut its channel into it.
            bed[k] = onTerrain[k] ? (shapesLandscape ? ground[k] : std::min(ground[k], channel)) : channel;
            fill[k] = surface[k];
        }
    } else if (shape == ShallowWaterShape::Lake) {
        // Basin inside the closed shoreline, deepening over shoreWidth.
        std::vector<Math::Vec3> poly = SplinePolyline(spline, position, true);
        const f32 surfaceY = position.y;
        const f32 shore = std::max(c.shoreWidth, 0.0f);
        std::vector<f32> dist;
        distances(poly, true, shore + dx, dist, nullptr);
        for (u32 j = 0; j < grid.nz; ++j) {
            const f32 z = cellZ(j);
            for (u32 i = 0; i < grid.nx; ++i) {
                const f32 x = cellX(i);
                bool inside = false;  // even-odd rule
                for (usize s = 0, t = poly.size() - 1; s < poly.size(); t = s++) {
                    const Math::Vec3& a = poly[s];
                    const Math::Vec3& b = poly[t];
                    if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) inside = !inside;
                }
                const usize k = grid.Index(i, j);
                if (!inside) {
                    if (shapesLandscape && onTerrain[k]) bed[k] = ground[k];
                    else wall[k] = 1;
                    continue;
                }
                const f32 ramp = shore > 1e-4f ? std::min(dist[k] / shore, 1.0f) : 1.0f;
                const f32 basin = surfaceY - depth * ramp;
                bed[k] = onTerrain[k] ? (shapesLandscape ? ground[k] : std::min(ground[k], basin)) : basin;
                fill[k] = surfaceY;
            }
        }
    } else {
        for (usize k = 0; k < cells; ++k) bed[k] = ground[k];
        for (u32 j = 0; j < grid.nz; ++j)
            for (u32 i = 0; i < grid.nx; ++i)
                fill[grid.Index(i, j)] = FloorAt(c, position, cellX(i), cellZ(j)) + std::max(c.initialDepth, 0.0f);
    }

    // Colliders, twice: a collider resting on another (a wall on a raised
    // channel floor) counts once the one below it has raised the bed.
    for (int pass = 0; c.collidersShapeBed && pass < 2; ++pass) {
        const f32 minX = grid.origin.x - 0.5f * dx, maxX = grid.origin.x + (grid.nx - 0.5f) * dx;
        const f32 minZ = grid.origin.y - 0.5f * dx, maxZ = grid.origin.y + (grid.nz - 0.5f) * dx;
        // A collider becomes a solid column of the bed where its lowest point is
        // within reach of the bed (rocks, banks, piers, dams, walls on raised
        // floors); things well above the water (bridge decks) are left out.
        const f32 reach = std::max({c.initialDepth, c.depth, 1.0f}) + 2.0f;
        auto raise = [&](f32 x0, f32 x1, f32 z0, f32 z1, auto&& column) {
            const i32 i0 = std::max(0, static_cast<i32>(std::floor((x0 - grid.origin.x) / dx)));
            const i32 i1 = std::min(static_cast<i32>(grid.nx) - 1, static_cast<i32>(std::ceil((x1 - grid.origin.x) / dx)));
            const i32 j0 = std::max(0, static_cast<i32>(std::floor((z0 - grid.origin.y) / dx)));
            const i32 j1 = std::min(static_cast<i32>(grid.nz) - 1, static_cast<i32>(std::ceil((z1 - grid.origin.y) / dx)));
            for (i32 j = j0; j <= j1; ++j)
                for (i32 i = i0; i <= i1; ++i) {
                    const f32 x = grid.origin.x + i * dx, z = grid.origin.y + j * dx;
                    f32 bottom = 0.0f, top = 0.0f;
                    if (!column(x, z, bottom, top)) continue;
                    const usize k = grid.Index(static_cast<u32>(i), static_cast<u32>(j));
                    if (wall[k] || bottom > bed[k] + reach) continue;
                    bed[k] = std::max(bed[k], top);
                }
        };
        for (auto [e, tf, box] : reg.view<const TransformComponent, const BoxColliderComponent>().each()) {
            if (e == region || box.isTrigger || !IsStaticSolid(reg, e)) continue;
            const Math::Mat4 m = tf.Matrix();
            const Math::Mat4 inv = Math::Inverse(m);
            const Math::Vec3 he = box.halfExtents;
            // World AABB from the 8 corners.
            Math::Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
            for (int k = 0; k < 8; ++k) {
                const Math::Vec3 p{(k & 1 ? he.x : -he.x), (k & 2 ? he.y : -he.y), (k & 4 ? he.z : -he.z)};
                const Math::Vec3 w{m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
                                   m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
                                   m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
                lo = {std::min(lo.x, w.x), std::min(lo.y, w.y), std::min(lo.z, w.z)};
                hi = {std::max(hi.x, w.x), std::max(hi.y, w.y), std::max(hi.z, w.z)};
            }
            if (hi.x < minX || lo.x > maxX || hi.z < minZ || lo.z > maxZ) continue;
            h.V3(tf.position); h.V3(tf.rotationEuler); h.V3(tf.scale); h.V3(he);
            raise(lo.x, hi.x, lo.z, hi.z, [&](f32 x, f32 z, f32& bottom, f32& top) {
                // Vertical line (x, t, z) in box space: a + b t; clip to the slabs.
                f32 tMin = -1e30f, tMax = 1e30f;
                const f32 half[3] = {he.x, he.y, he.z};
                for (int k = 0; k < 3; ++k) {
                    const f32 a = inv.m[k] * x + inv.m[8 + k] * z + inv.m[12 + k];
                    const f32 b = inv.m[4 + k];
                    if (std::abs(b) < 1e-8f) {
                        if (std::abs(a) > half[k]) return false;
                        continue;
                    }
                    f32 t0 = (-half[k] - a) / b, t1 = (half[k] - a) / b;
                    if (t0 > t1) std::swap(t0, t1);
                    tMin = std::max(tMin, t0);
                    tMax = std::min(tMax, t1);
                }
                if (tMin > tMax) return false;
                bottom = tMin;
                top = tMax;
                return true;
            });
        }
        for (auto [e, tf, sphere] : reg.view<const TransformComponent, const SphereColliderComponent>().each()) {
            if (e == region || sphere.isTrigger || !IsStaticSolid(reg, e)) continue;
            const f32 r = sphere.radius * std::max({std::abs(tf.scale.x), std::abs(tf.scale.y), std::abs(tf.scale.z)});
            const Math::Vec3 p = tf.position;
            if (p.x + r < minX || p.x - r > maxX || p.z + r < minZ || p.z - r > maxZ) continue;
            h.V3(p); h.F(r);
            raise(p.x - r, p.x + r, p.z - r, p.z + r, [&](f32 x, f32 z, f32& bottom, f32& top) {
                const f32 d2 = (x - p.x) * (x - p.x) + (z - p.z) * (z - p.z);
                if (d2 > r * r) return false;
                const f32 s = std::sqrt(r * r - d2);
                bottom = p.y - s;
                top = p.y + s;
                return true;
            });
        }
        for (auto [e, tf, cap] : reg.view<const TransformComponent, const CapsuleColliderComponent>().each()) {
            if (e == region || cap.isTrigger || !IsStaticSolid(reg, e)) continue;
            const Math::Mat4 m = tf.Matrix();
            const f32 r = cap.radius * std::max(std::abs(tf.scale.x), std::abs(tf.scale.z));
            // Segment along the local Y axis (scaled by the transform).
            const Math::Vec3 axis{m.m[4] * cap.halfHeight, m.m[5] * cap.halfHeight, m.m[6] * cap.halfHeight};
            const Math::Vec3 a = tf.position - axis, b = tf.position + axis;
            const f32 x0 = std::min(a.x, b.x) - r, x1 = std::max(a.x, b.x) + r;
            const f32 z0 = std::min(a.z, b.z) - r, z1 = std::max(a.z, b.z) + r;
            if (x1 < minX || x0 > maxX || z1 < minZ || z0 > maxZ) continue;
            h.V3(tf.position); h.V3(tf.rotationEuler); h.V3(tf.scale); h.F(cap.radius); h.F(cap.halfHeight);
            raise(x0, x1, z0, z1, [&](f32 x, f32 z, f32& bottom, f32& top) {
                bool hit = false;
                bottom = 1e30f;
                top = -1e30f;
                for (int s = 0; s <= 16; ++s) {
                    const f32 t = s / 16.0f;
                    const Math::Vec3 q = a + (b - a) * t;
                    const f32 d2 = (x - q.x) * (x - q.x) + (z - q.z) * (z - q.z);
                    if (d2 > r * r) continue;
                    const f32 hh = std::sqrt(r * r - d2);
                    bottom = std::min(bottom, q.y - hh);
                    top = std::max(top, q.y + hh);
                    hit = true;
                }
                return hit;
            });
        }
    }

    // Outside the shape: walls well above any water.
    f32 top = -1e30f;
    for (usize k = 0; k < cells; ++k)
        if (!wall[k]) top = std::max({top, bed[k], fill[k]});
    const f32 wallY = (top > -1e29f ? top : position.y) + 50.0f;
    for (usize k = 0; k < cells; ++k)
        if (wall[k]) bed[k] = wallY;
    if (level) *level = std::move(fill);
    if (key) *key = ShallowWaterBedKey(scene, region, c, position, grid);
}

void MigrateLegacyShallowWaterSplines(Scene& scene) {
    auto& reg = scene.Registry();
    std::vector<Entity> legacy;
    for (auto [e, c] : reg.view<FluidShallowWaterComponent>().each())
        if (!c.splinePoints.empty()) legacy.push_back(e);
    for (Entity e : legacy) {
        auto& c = reg.get<FluidShallowWaterComponent>(e);
        if (!reg.all_of<Spline::SplineComponent>(e)) {
            Spline::SplineComponent spline;
            spline.points = c.splinePoints;
            spline.closed = c.shape == static_cast<u32>(ShallowWaterShape::Lake);
            reg.emplace<Spline::SplineComponent>(e, std::move(spline));
        }
        c.splinePoints.clear();
        c.generated = true;           // it was simulated before: keep it that way
        c.affectLandscape = false;    // and leave its landscape as it was (opt in)
    }
}

bool ShallowWaterBodyActive(const Scene& scene, Entity e, const FluidShallowWaterComponent& c) {
    if (!c.enabled) return false;
    const auto shape = static_cast<ShallowWaterShape>(c.shape);
    if (shape == ShallowWaterShape::Rectangle) return true;
    // River / lake: only once the user generated it from a finished spline.
    const auto* spline = scene.Registry().try_get<const Spline::SplineComponent>(e);
    return c.generated && spline && ShapeOf(c, spline) == shape;
}

void ShallowWaterService::Sync(Scene& scene, f32 seconds) {
    auto& reg = scene.Registry();
    MigrateLegacyShallowWaterSplines(scene);
    std::vector<ShallowWaterRegion> next;
    for (auto [e, tf, c] : reg.view<const TransformComponent, FluidShallowWaterComponent>().each()) {
        if (!ShallowWaterBodyActive(scene, e, c)) continue;
        const auto* spline = reg.try_get<const Spline::SplineComponent>(e);
        Hasher id;
        id.U(reinterpret_cast<uintptr_t>(&scene));
        id.U(static_cast<u64>(entt::to_integral(e)));
        ShallowWaterRegion region;
        auto old = std::find_if(m_regions.begin(), m_regions.end(),
                                [&](const ShallowWaterRegion& r) { return r.identity == id.value; });
        if (old != m_regions.end()) region = std::move(*old);
        region.entity = e;
        region.identity = id.value;

        const ShallowWaterGrid grid = ShallowWaterGridFor(c, spline, tf.position);
        const bool river = ShapeOf(c, spline) == ShallowWaterShape::River;
        // The bed is rebuilt only when something it depends on changed.
        const u64 bedKey = ShallowWaterBedKey(scene, e, c, tf.position, grid);
        Hasher reset;
        reset.U(grid.nx); reset.U(grid.nz); reset.F(grid.cellSize);
        reset.F(grid.origin.x); reset.F(grid.origin.y);
        reset.F(c.initialVelocity.x); reset.F(c.initialVelocity.y);
        reset.U(ShallowWaterShapeKey(c, spline, tf.position));
        // The water restarts only when the body itself changes (its shape,
        // position, settings, Regenerate Water) - not when other objects move
        // (they reshape the bed under the running water). A river that shapes
        // the landscape also runs again once its own landscape edit was
        // applied (after a point drag ends), not into the old ground.
        reset.U(c.regenerate);
        if (river && c.affectLandscape && c.generated) {
            Hasher patch;
            patch.Bytes(c.landscapePatch.data(), c.landscapePatch.size());
            reset.U(patch.value);
        }
        const bool resetChanged = reset.value != region.resetKey;

        std::vector<f32> fillLevel;
        if (resetChanged || bedKey != region.bedKey || region.bed.size() != grid.Cells()) {
            BuildShallowWaterBed(scene, e, c, tf.position, grid, region.bed, nullptr, &fillLevel);
            // Spline guide for the GPU (river / lake): the surface the spline
            // asks for inside the shape; outside it (open terrain) the water
            // drains; walls need nothing.
            region.guide.clear();
            if (ShapeOf(c, spline) != ShallowWaterShape::Rectangle && fillLevel.size() == grid.Cells()) {
                f32 topFill = -1e30f;
                for (const f32 f : fillLevel) topFill = std::max(topFill, f);
                region.guide.resize(grid.Cells());
                // A river flowing into a lake / the ocean: its cells there are
                // sinks (the water leaves this region quickly and the lake
                // gains it), so the two surfaces do not overlap or pile up.
                const std::vector<LakeShape> lakes = river ? GatherLakes(scene, e) : std::vector<LakeShape>{};
                f32 sea = 0.0f;
                const bool hasSea = river && SeaLevel(scene, sea);
                for (usize k = 0; k < grid.Cells(); ++k) {
                    const bool inside = fillLevel[k] > -1e29f;
                    const bool wall = !inside && region.bed[k] > topFill + 25.0f;
                    f32 flag = (!inside && !wall) ? 1.0f : 0.0f;
                    if (!wall && river) {
                        const f32 x = grid.origin.x + static_cast<f32>(k % grid.nx) * grid.cellSize;
                        const f32 z = grid.origin.y + static_cast<f32>(k / grid.nx) * grid.cellSize;
                        bool sink = hasSea && region.bed[k] < sea - 0.05f;
                        for (const LakeShape& lake : lakes)
                            if (!sink && InsidePolygon(lake.poly, x, z)) sink = true;
                        if (sink) flag = 2.0f;
                    }
                    region.guide[k] = {inside && flag < 1.5f ? fillLevel[k] : -1e30f, flag};
                }
            }
        }
        region.bedKey = bedKey;
        region.grid = grid;
        if (resetChanged) {
            region.resetKey = reset.value;
            region.time = 0.0f;
            region.state.clear();
            region.hasState = false;
            region.initialState.assign(grid.Cells(), Math::Vec4{0.0f, 0.0f, 0.0f, 0.0f});
            // Fill to the body's still surface (river: the spline; lake: the
            // actor's height; rectangle: floor + initialDepth). Obstacles
            // above it stay dry. A river instead starts dry and runs from its
            // source down to its end: its inflow is boosted until it holds
            // that volume (no collapsing wall of water after an edit).
            f64 fillVolume = 0.0;
            for (u32 j = 0; j < grid.nz; ++j)
                for (u32 i = 0; i < grid.nx; ++i) {
                    const usize k = grid.Index(i, j);
                    if (k >= fillLevel.size() || fillLevel[k] < -1e29f) continue;
                    const f32 hgt = std::max(fillLevel[k] - region.bed[k], 0.0f);
                    if (hgt <= ShallowWaterSolver::kDryDepth) continue;
                    fillVolume += hgt;
                    if (river) continue;
                    region.initialState[k] = {hgt, hgt * c.initialVelocity.x, hgt * c.initialVelocity.y, 0.0f};
                }
            region.primeVolume = river ? static_cast<f32>(fillVolume * grid.cellSize * grid.cellSize) : 0.0f;
            region.primed = !river;
            region.maxWaveSpeed = ShallowWaterMaxWaveSpeed(region.initialState.data(), region.initialState.size());
            f64 vol = 0.0;
            for (const Math::Vec4& s : region.initialState) vol += s.x;
            region.volume = static_cast<f32>(vol * grid.cellSize * grid.cellSize);
        }
        region.time += std::max(seconds, 0.0f);
        region.params.manning = std::max(c.bedRoughness, 0.0f);
        region.params.openEdges = (c.openPosX ? kShallowEdgePosX : 0u) | (c.openNegX ? kShallowEdgeNegX : 0u) |
                                  (c.openPosZ ? kShallowEdgePosZ : 0u) | (c.openNegZ ? kShallowEdgeNegZ : 0u);
        // A body on real (shaped) terrain: water that runs off the banks leaves
        // the region instead of piling up against its border.
        if (ShapeOf(c, spline) != ShallowWaterShape::Rectangle && c.affectLandscape && c.generated)
            region.params.openEdges = kShallowEdgePosX | kShallowEdgeNegX | kShallowEdgePosZ | kShallowEdgeNegZ;
        region.matchSplineRate = std::max(c.matchSplineRate, 0.0f);
        region.removeOutsideRate = std::max(c.removeOutsideRate, 0.0f);
        region.surfaceMaterial = c.surfaceMaterial;
        region.foamAmount = std::max(c.foamAmount, 0.0f);
        region.foamColor = c.foamColor;
        c.waterVolume = region.volume;

        // Sources and drains inside the region.
        region.sources.clear();
        const f32 dx = grid.cellSize;
        const f32 minX = grid.origin.x - 0.5f * dx, maxX = grid.origin.x + (grid.nx - 0.5f) * dx;
        const f32 minZ = grid.origin.y - 0.5f * dx, maxZ = grid.origin.y + (grid.nz - 0.5f) * dx;
        auto inside = [&](const Math::Vec3& p) { return p.x >= minX && p.x <= maxX && p.z >= minZ && p.z <= maxZ; };
        // River: its flow enters at the first spline point (moving along the
        // spline) and leaves at the last.
        if (!region.primed && region.volume >= 0.9f * region.primeVolume) region.primed = true;
        if (river && (c.riverFlow > 0.0f || !region.primed)) {
            const Math::Vec3 a = tf.position + spline->points.front();
            const Math::Vec3 a1 = tf.position + spline->points[1];
            const Math::Vec3 b = tf.position + spline->points.back();
            const f32 hw = 0.5f * std::max(c.width, 0.2f);
            Math::Vec2 dir{a1.x - a.x, a1.z - a.z};
            const f32 len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            dir = len > 1e-4f ? Math::Vec2{dir.x / len, dir.y / len} : Math::Vec2{1.0f, 0.0f};
            ShallowWaterSource in;
            in.centre = {a.x, a.z};
            in.halfExtents = {std::max(0.5f * hw, dx), std::max(0.5f * hw, dx)};
            // Priming: fill the channel in about kPrimeSeconds, then the
            // river's own flow.
            // The boost never exceeds what the channel carries at a brisk
            // 1.5 m/s, so priming does not flood the banks.
            constexpr f32 kPrimeSeconds = 40.0f;
            const f32 capacity = std::max(c.width, 0.2f) * std::max(c.depth, 0.2f) * 0.5f * 1.5f;
            const f32 boost = region.primed ? 0.0f : std::min(region.primeVolume / kPrimeSeconds, capacity);
            in.rate = std::max(c.riverFlow, 0.0f) + boost;
            const f32 speed = std::clamp(in.rate / std::max(c.width * std::max(c.depth, 0.2f), 0.05f), 0.2f, 2.5f);
            in.velocity = {dir.x * speed, dir.y * speed};
            in.axis = dir;
            region.sources.push_back(in);
            ShallowWaterSource out;
            out.centre = {b.x, b.z};
            // The end takes the whole channel width, so water does not pile
            // up and spill where the river stops.
            const Math::Vec3 b0 = tf.position + spline->points[spline->points.size() - 2];
            Math::Vec2 endDir{b.x - b0.x, b.z - b0.z};
            const f32 endLen = std::sqrt(endDir.x * endDir.x + endDir.y * endDir.y);
            endDir = endLen > 1e-4f ? Math::Vec2{endDir.x / endLen, endDir.y / endLen} : Math::Vec2{1.0f, 0.0f};
            out.halfExtents = {std::max(hw, dx), std::max(hw, dx)};
            out.axis = endDir;
            out.rate = 10.0f;
            out.drain = true;
            region.sources.push_back(out);
            region.mouth = {b.x, b.z};
            region.mouthDir = endDir;
            region.mouthHalfWidth = hw;
            region.mouthFlow = std::max(c.riverFlow, 0.0f);
        }
        for (auto [se, stf, em] : reg.view<const TransformComponent, const FluidEmitterComponent>().each()) {
            if (!em.enabled || em.flowRate <= 0.0f || !inside(stf.position)) continue;
            ShallowWaterSource s = SourceBox(stf, {em.radius, em.radius, em.radius}, dx);
            s.rate = em.flowRate;
            // Flow Velocity is in the source's local space: it turns with it.
            const Math::Vec3 v = RotateByTransform(stf, em.initialVelocity);
            s.velocity = {v.x, v.z};
            region.sources.push_back(s);
        }
        for (auto [se, stf, dr] : reg.view<const TransformComponent, const FluidDrainComponent>().each()) {
            if (!dr.enabled || !inside(stf.position)) continue;
            ShallowWaterSource s = SourceBox(stf, dr.halfExtents, dx);
            s.rate = 4.0f;  // drains a cell's depth with a 0.25 s time constant
            s.drain = true;
            region.sources.push_back(s);
        }
        next.push_back(std::move(region));
    }
    // Rivers ending in a lake feed it: the lake gains the river's flow where
    // the river enters (the river's own water there drains as a sink).
    for (ShallowWaterRegion& riverRegion : next) {
        if (riverRegion.mouthFlow <= 0.0f) continue;
        const std::vector<LakeShape> lakes = GatherLakes(scene, riverRegion.entity);
        for (ShallowWaterRegion& lakeRegion : next) {
            if (&lakeRegion == &riverRegion) continue;
            bool feeds = false;
            for (const LakeShape& lake : lakes)
                if (lake.entity == lakeRegion.entity && InsidePolygon(lake.poly, riverRegion.mouth.x, riverRegion.mouth.y))
                    feeds = true;
            if (!feeds) continue;
            ShallowWaterSource in;
            in.centre = riverRegion.mouth;
            const f32 half = std::max(riverRegion.mouthHalfWidth, lakeRegion.grid.cellSize);
            in.halfExtents = {half, half};
            in.axis = riverRegion.mouthDir;
            in.rate = riverRegion.mouthFlow;
            in.velocity = riverRegion.mouthDir * 0.5f;
            lakeRegion.sources.push_back(in);
        }
    }
    m_regions = std::move(next);
}

// ---- Landscape shaping ----
namespace {

struct LandscapeFrame {
    Terrain::TerrainConfig config;
    Math::Mat4 localFromWorld;
    f32 scaleXZ = 1.0f;  // world metres per local metre (horizontal)
    f32 scaleY = 1.0f;   // world metres per local metre (vertical)
};

LandscapeFrame FrameOf(const LandscapeComponent& land, const Math::Mat4& landscapeWorld) {
    LandscapeFrame f;
    f.config = Terrain::TerrainConfig{land.sectionSize, land.componentsX, land.componentsY, land.quadSize,
                                      land.heightScale};
    f.localFromWorld = Math::Inverse(landscapeWorld);
    auto length = [](f32 x, f32 y, f32 z) { return std::sqrt(x * x + y * y + z * z); };
    const f32 sx = length(landscapeWorld.m[0], landscapeWorld.m[1], landscapeWorld.m[2]);
    const f32 sz = length(landscapeWorld.m[8], landscapeWorld.m[9], landscapeWorld.m[10]);
    f.scaleXZ = std::max(0.5f * (sx + sz), 1e-4f);
    f.scaleY = std::max(length(landscapeWorld.m[4], landscapeWorld.m[5], landscapeWorld.m[6]), 1e-4f);
    return f;
}

// The body's spline in landscape-local space (heights included), closed for lakes.
std::vector<Math::Vec3> LocalPolyline(const FluidShallowWaterComponent& c, const Spline::SplineComponent& spline,
                                      const Math::Vec3& position, const LandscapeFrame& f, bool& lake) {
    lake = c.shape == static_cast<u32>(ShallowWaterShape::Lake);
    std::vector<Math::Vec3> poly = SplinePolyline(&spline, position, lake);
    // A lake's surface is the actor's height (as its water).
    if (lake)
        for (Math::Vec3& p : poly) p.y = position.y;
    for (Math::Vec3& p : poly) p = TransformPoint(f.localFromWorld, p);
    return poly;
}

f32 Smooth01(f32 t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

bool ShallowWaterLandscapeRect(const FluidShallowWaterComponent& c, const Spline::SplineComponent& spline,
                               const Math::Vec3& position, const LandscapeComponent& land,
                               const Math::Mat4& landscapeWorld, WaterLandscapeRect& rect) {
    rect = {};
    const ShallowWaterShape shape = ShapeOf(c, &spline);
    if (shape == ShallowWaterShape::Rectangle) return false;
    const LandscapeFrame f = FrameOf(land, landscapeWorld);
    if (f.config.VertsX() < 2 || f.config.VertsY() < 2 || f.config.quadSize <= 0.0f) return false;
    bool lake = false;
    const std::vector<Math::Vec3> poly = LocalPolyline(c, spline, position, f, lake);
    if (poly.size() < 2) return false;
    const f32 reach = (lake ? 0.0f : 0.5f * std::max(c.width, 0.2f)) / f.scaleXZ +
                      std::max(c.bankFalloff, 0.0f) / f.scaleXZ + f.config.quadSize;
    f32 x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
    for (const Math::Vec3& p : poly) {
        x0 = std::min(x0, p.x); x1 = std::max(x1, p.x);
        z0 = std::min(z0, p.z); z1 = std::max(z1, p.z);
    }
    const f32 halfX = f.config.ExtentX() * 0.5f, halfZ = f.config.ExtentY() * 0.5f, q = f.config.quadSize;
    const i64 i0 = std::max<i64>(0, static_cast<i64>(std::floor((x0 - reach + halfX) / q)));
    const i64 i1 = std::min<i64>(f.config.VertsX() - 1, static_cast<i64>(std::ceil((x1 + reach + halfX) / q)));
    const i64 j0 = std::max<i64>(0, static_cast<i64>(std::floor((z0 - reach + halfZ) / q)));
    const i64 j1 = std::min<i64>(f.config.VertsY() - 1, static_cast<i64>(std::ceil((z1 + reach + halfZ) / q)));
    if (i1 < i0 || j1 < j0) return false;
    rect = {static_cast<u32>(i0), static_cast<u32>(j0), static_cast<u32>(i1 - i0 + 1), static_cast<u32>(j1 - j0 + 1)};
    return true;
}

void ShapeLandscapeForWaterBody(const FluidShallowWaterComponent& c, const Spline::SplineComponent& spline,
                                const Math::Vec3& position, const LandscapeComponent& land,
                                const Math::Mat4& landscapeWorld, const WaterLandscapeRect& rect,
                                std::vector<u16>& heights) {
    if (heights.size() != rect.Count() || rect.Count() == 0) return;
    const LandscapeFrame f = FrameOf(land, landscapeWorld);
    bool lake = false;
    const std::vector<Math::Vec3> poly = LocalPolyline(c, spline, position, f, lake);
    if (poly.size() < 2) return;
    const f32 mid = static_cast<f32>(Terrain::kHeightMidpoint);
    const f32 heightScale = std::max(f.config.heightScale, 1e-3f);
    auto toLocal = [&](u16 raw) { return (static_cast<f32>(raw) - mid) / mid * heightScale; };
    auto toRaw = [&](f32 y) {
        return static_cast<u16>(std::clamp(std::round(mid + y / heightScale * mid), 0.0f, 65535.0f));
    };
    // Sizes in landscape-local metres.
    const f32 hw = 0.5f * std::max(c.width, 0.2f) / f.scaleXZ;
    const f32 depth = std::max(c.depth, 0.0f) / f.scaleY;
    const f32 bank = std::max(c.bankFalloff, 0.0f) / f.scaleXZ;
    const f32 shore = std::max(c.shoreWidth, 0.0f) / f.scaleXZ;
    // Banks stand clearly above the water (a third of the depth, at least
    // 0.3 m), so a river at its spline level does not spill over them.
    const f32 freeboard = std::min(std::max(0.3f / f.scaleY, 0.35f * depth), depth);
    const usize segs = lake ? poly.size() : poly.size() - 1;
    const f32 halfX = f.config.ExtentX() * 0.5f, halfZ = f.config.ExtentY() * 0.5f, q = f.config.quadSize;

    for (u32 j = 0; j < rect.h; ++j) {
        const f32 z = static_cast<f32>(rect.z0 + j) * q - halfZ;
        for (u32 i = 0; i < rect.w; ++i) {
            const f32 x = static_cast<f32>(rect.x0 + i) * q - halfX;
            // Nearest point of the spline (xz) and its height.
            f32 best = 1e30f, surface = poly.front().y;
            for (usize s = 0; s < segs; ++s) {
                const Math::Vec3& a = poly[s];
                const Math::Vec3& b = poly[(s + 1) % poly.size()];
                const f32 ex = b.x - a.x, ez = b.z - a.z, len2 = ex * ex + ez * ez;
                const f32 px = x - a.x, pz = z - a.z;
                const f32 t = len2 > 1e-12f ? std::clamp((px * ex + pz * ez) / len2, 0.0f, 1.0f) : 0.0f;
                const f32 qx = px - t * ex, qz = pz - t * ez;
                const f32 d2 = qx * qx + qz * qz;
                if (d2 < best) {
                    best = d2;
                    surface = a.y + t * (b.y - a.y);
                }
            }
            const f32 d = std::sqrt(best);
            u16& raw = heights[static_cast<usize>(j) * rect.w + i];
            const f32 original = toLocal(raw);
            f32 target = original;
            if (!lake) {
                if (d <= hw) {
                    const f32 r = d / hw;  // channel: parabolic, bottom `depth` under the surface
                    target = surface + freeboard - (depth + freeboard) * (1.0f - r * r);
                } else if (bank > 1e-5f && d < hw + bank) {
                    target = surface + freeboard + (original - surface - freeboard) * Smooth01((d - hw) / bank);
                } else {
                    continue;
                }
            } else {
                bool inside = false;  // even-odd rule
                for (usize s = 0, t = poly.size() - 1; s < poly.size(); t = s++) {
                    const Math::Vec3& a = poly[s];
                    const Math::Vec3& b = poly[t];
                    if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) inside = !inside;
                }
                if (inside) {
                    const f32 ramp = shore > 1e-4f ? std::min(d / shore, 1.0f) : 1.0f;
                    target = surface + freeboard - (depth + freeboard) * ramp;
                } else if (bank > 1e-5f && d < bank) {
                    target = surface + freeboard + (original - surface - freeboard) * Smooth01(d / bank);
                } else {
                    continue;
                }
            }
            raw = toRaw(target);
        }
    }
}

std::string EncodeWaterLandscapePatch(u32 landscapeId, const WaterLandscapeRect& rect, const std::vector<u16>& original) {
    if (rect.Count() == 0 || original.size() != rect.Count()) return {};
    return std::to_string(landscapeId) + "," + std::to_string(rect.x0) + "," + std::to_string(rect.z0) + "," +
           std::to_string(rect.w) + "," + std::to_string(rect.h) + ";" + Terrain::TerrainIO::EncodeHeights(original);
}

bool DecodeWaterLandscapePatch(const std::string& patch, u32& landscapeId, WaterLandscapeRect& rect,
                               std::vector<u16>& original) {
    const usize semi = patch.find(';');
    if (semi == std::string::npos) return false;
    u32 v[5] = {};
    usize at = 0;
    for (int k = 0; k < 5; ++k) {
        const usize end = k < 4 ? patch.find(',', at) : semi;
        if (end == std::string::npos || end > semi || end == at) return false;
        u64 value = 0;
        for (usize i = at; i < end; ++i) {
            if (patch[i] < '0' || patch[i] > '9') return false;
            value = value * 10 + static_cast<u64>(patch[i] - '0');
            if (value > 0xFFFFFFFFull) return false;
        }
        v[k] = static_cast<u32>(value);
        at = end + 1;
    }
    WaterLandscapeRect r{v[1], v[2], v[3], v[4]};
    if (r.Count() == 0) return false;
    auto heights = Terrain::TerrainIO::DecodeHeights(patch.substr(semi + 1), r.Count());
    if (!heights) return false;
    landscapeId = v[0];
    rect = r;
    original = std::move(*heights);
    return true;
}

void ShallowWaterService::SetReadback(u64 identity, u64 resetKey, const Math::Vec4* state, usize count) {
    for (ShallowWaterRegion& r : m_regions) {
        if (r.identity != identity) continue;
        if (r.resetKey != resetKey || count != r.grid.Cells() || !state) return;
        r.state.assign(state, state + count);
        r.hasState = true;
        r.maxWaveSpeed = ShallowWaterMaxWaveSpeed(state, count);
        f64 vol = 0.0;
        for (usize i = 0; i < count; ++i) vol += state[i].x;
        r.volume = static_cast<f32>(vol * r.grid.cellSize * r.grid.cellSize);
        return;
    }
}

bool ShallowWaterService::Sample(f32 x, f32 z, f32& surfaceY, Math::Vec3& velocity) const {
    for (const ShallowWaterRegion& r : m_regions) {
        const ShallowWaterGrid& g = r.grid;
        const f32 fx = (x - g.origin.x) / g.cellSize, fz = (z - g.origin.y) / g.cellSize;
        if (fx < -0.5f || fz < -0.5f || fx > g.nx - 0.5f || fz > g.nz - 0.5f) continue;
        const std::vector<Math::Vec4>& s = r.hasState ? r.state : r.initialState;
        if (s.size() != g.Cells() || r.bed.size() != g.Cells()) return false;
        // Bilinear over the wet corners of the surrounding cells.
        const f32 cx = std::clamp(fx, 0.0f, static_cast<f32>(g.nx - 1));
        const f32 cz = std::clamp(fz, 0.0f, static_cast<f32>(g.nz - 1));
        const u32 i0 = std::min(static_cast<u32>(cx), g.nx - 2), j0 = std::min(static_cast<u32>(cz), g.nz - 2);
        const f32 tx = cx - i0, tz = cz - j0;
        f32 wsum = 0.0f, ysum = 0.0f;
        Math::Vec3 vsum{0.0f, 0.0f, 0.0f};
        for (u32 c = 0; c < 4; ++c) {
            const u32 i = i0 + (c & 1u), j = j0 + (c >> 1);
            const f32 w = ((c & 1u) ? tx : 1.0f - tx) * ((c >> 1) ? tz : 1.0f - tz);
            const Math::Vec4& v = s[g.Index(i, j)];
            if (v.x < 0.01f || w <= 0.0f) continue;
            wsum += w;
            ysum += w * (r.bed[g.Index(i, j)] + v.x);
            vsum = vsum + Math::Vec3{v.y / v.x, 0.0f, v.z / v.x} * w;
        }
        if (wsum < 0.25f) return false;  // mostly dry here
        surfaceY = ysum / wsum;
        velocity = vsum * (1.0f / wsum);
        return true;
    }
    return false;
}

}  // namespace Luma::Fluid
