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

ShallowWaterShape ShapeOf(const FluidShallowWaterComponent& c) {
    const auto shape = static_cast<ShallowWaterShape>(c.shape);
    if (shape == ShallowWaterShape::River && c.splinePoints.size() >= 2) return shape;
    if (shape == ShallowWaterShape::Lake && c.splinePoints.size() >= 3) return shape;
    return ShallowWaterShape::Rectangle;
}

Math::Vec3 CatmullRom(const Math::Vec3& p0, const Math::Vec3& p1, const Math::Vec3& p2, const Math::Vec3& p3, f32 t) {
    const f32 t2 = t * t, t3 = t2 * t;
    return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
}

// World polyline through the spline points (Catmull-Rom), closed for lakes.
std::vector<Math::Vec3> SplinePolyline(const FluidShallowWaterComponent& c, const Math::Vec3& position, bool closed) {
    const std::vector<Math::Vec3>& p = c.splinePoints;
    const usize n = p.size();
    std::vector<Math::Vec3> out;
    if (n < 2) return out;
    auto at = [&](i64 i) {
        if (closed) return position + p[static_cast<usize>(((i % static_cast<i64>(n)) + n) % n)];
        return position + p[static_cast<usize>(std::clamp<i64>(i, 0, static_cast<i64>(n) - 1))];
    };
    const usize segments = closed ? n : n - 1;
    constexpr int kPerSegment = 12;
    for (usize s = 0; s < segments; ++s)
        for (int k = 0; k < kPerSegment; ++k)
            out.push_back(CatmullRom(at(static_cast<i64>(s) - 1), at(static_cast<i64>(s)), at(static_cast<i64>(s) + 1),
                                     at(static_cast<i64>(s) + 2), static_cast<f32>(k) / kPerSegment));
    if (!closed) out.push_back(at(static_cast<i64>(n) - 1));
    return out;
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
            if (heights) terrain->Adopt(config, std::move(*heights), {}, {});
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

ShallowWaterGrid ShallowWaterGridFor(const FluidShallowWaterComponent& c, const Math::Vec3& position) {
    ShallowWaterGrid grid;
    // Extent: the rectangle, or the spline's bounds plus the channel / a margin.
    f32 cx = position.x, cz = position.z, sx = std::max(c.size.x, 0.5f), sz = std::max(c.size.y, 0.5f);
    const ShallowWaterShape shape = ShapeOf(c);
    if (shape != ShallowWaterShape::Rectangle) {
        const std::vector<Math::Vec3> poly = SplinePolyline(c, position, shape == ShallowWaterShape::Lake);
        f32 x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
        for (const Math::Vec3& p : poly) {
            x0 = std::min(x0, p.x); x1 = std::max(x1, p.x);
            z0 = std::min(z0, p.z); z1 = std::max(z1, p.z);
        }
        const f32 pad = (shape == ShallowWaterShape::River ? 0.5f * std::max(c.width, 0.2f) : 0.0f) +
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

std::vector<Math::Vec3> ShallowWaterSplinePolyline(const FluidShallowWaterComponent& c, const Math::Vec3& position) {
    const ShallowWaterShape shape = ShapeOf(c);
    if (shape == ShallowWaterShape::Rectangle) return {};
    std::vector<Math::Vec3> poly = SplinePolyline(c, position, shape == ShallowWaterShape::Lake);
    if (shape == ShallowWaterShape::Lake && !poly.empty()) poly.push_back(poly.front());
    return poly;
}

u64 ShallowWaterShapeKey(const FluidShallowWaterComponent& c, const Math::Vec3& position) {
    Hasher h;
    h.U(static_cast<u64>(ShapeOf(c)));
    h.V3(position);
    for (const Math::Vec3& p : c.splinePoints) h.V3(p);
    h.F(c.width); h.F(c.depth); h.F(c.shoreWidth); h.F(c.initialDepth);
    h.F(c.floorSlope.x); h.F(c.floorSlope.y);
    h.U(c.followTerrain ? 1u : 0u);
    return h.value;
}

u64 ShallowWaterBedKey(Scene& scene, Entity region, const FluidShallowWaterComponent& c,
                       const Math::Vec3& position, const ShallowWaterGrid& grid) {
    // Everything the bed depends on, cheap to evaluate every frame: the shape,
    // the grid, the landscapes (by revision) and the static colliders.
    auto& reg = scene.Registry();
    Hasher h;
    h.U(ShallowWaterShapeKey(c, position));
    h.U(grid.nx); h.U(grid.nz); h.F(grid.cellSize); h.F(grid.origin.x); h.F(grid.origin.y);
    h.U(c.collidersShapeBed ? 1u : 0u);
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
    const usize cells = grid.Cells();
    bed.resize(cells);
    constexpr f32 kNoWater = -1e30f;  // no NaN: the build may use fast floating point
    std::vector<f32> fill(cells, kNoWater);   // initial water surface per cell
    std::vector<u8> wall(cells, 0);           // outside the body's shape
    Hasher h;
    h.U(ShallowWaterShapeKey(c, position));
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

    const ShallowWaterShape shape = ShapeOf(c);
    const f32 depth = std::max(c.depth, 0.0f);
    if (shape == ShallowWaterShape::River) {
        // Channel: parabolic cross-section under the spline (the surface).
        const std::vector<Math::Vec3> poly = SplinePolyline(c, position, false);
        const f32 hw = 0.5f * std::max(c.width, 0.2f);
        std::vector<f32> dist, surface;
        distances(poly, false, hw + dx, dist, &surface);
        for (usize k = 0; k < cells; ++k) {
            if (dist[k] > hw) {
                wall[k] = 1;
                continue;
            }
            const f32 q = dist[k] / hw;
            const f32 channel = surface[k] - depth * (1.0f - q * q);
            bed[k] = onTerrain[k] ? std::min(ground[k], channel) : channel;
            fill[k] = surface[k];
        }
    } else if (shape == ShallowWaterShape::Lake) {
        // Basin inside the closed shoreline, deepening over shoreWidth.
        std::vector<Math::Vec3> poly = SplinePolyline(c, position, true);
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
                    wall[k] = 1;
                    continue;
                }
                const f32 ramp = shore > 1e-4f ? std::min(dist[k] / shore, 1.0f) : 1.0f;
                const f32 basin = surfaceY - depth * ramp;
                bed[k] = onTerrain[k] ? std::min(ground[k], basin) : basin;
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

void ShallowWaterService::Sync(Scene& scene, f32 seconds) {
    auto& reg = scene.Registry();
    std::vector<ShallowWaterRegion> next;
    for (auto [e, tf, c] : reg.view<const TransformComponent, FluidShallowWaterComponent>().each()) {
        if (!c.enabled) continue;
        Hasher id;
        id.U(reinterpret_cast<uintptr_t>(&scene));
        id.U(static_cast<u64>(entt::to_integral(e)));
        ShallowWaterRegion region;
        auto old = std::find_if(m_regions.begin(), m_regions.end(),
                                [&](const ShallowWaterRegion& r) { return r.identity == id.value; });
        if (old != m_regions.end()) region = std::move(*old);
        region.entity = e;
        region.identity = id.value;

        const ShallowWaterGrid grid = ShallowWaterGridFor(c, tf.position);
        Hasher reset;
        reset.U(grid.nx); reset.U(grid.nz); reset.F(grid.cellSize);
        reset.F(grid.origin.x); reset.F(grid.origin.y);
        reset.F(c.initialVelocity.x); reset.F(c.initialVelocity.y);
        reset.U(ShallowWaterShapeKey(c, tf.position));
        const bool resetChanged = reset.value != region.resetKey;

        // The bed is rebuilt only when something it depends on changed.
        const u64 bedKey = ShallowWaterBedKey(scene, e, c, tf.position, grid);
        std::vector<f32> fillLevel;
        if (resetChanged || bedKey != region.bedKey || region.bed.size() != grid.Cells())
            BuildShallowWaterBed(scene, e, c, tf.position, grid, region.bed, nullptr, &fillLevel);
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
            // above it stay dry.
            for (u32 j = 0; j < grid.nz; ++j)
                for (u32 i = 0; i < grid.nx; ++i) {
                    const usize k = grid.Index(i, j);
                    if (k >= fillLevel.size() || fillLevel[k] < -1e29f) continue;
                    const f32 hgt = std::max(fillLevel[k] - region.bed[k], 0.0f);
                    if (hgt <= ShallowWaterSolver::kDryDepth) continue;
                    region.initialState[k] = {hgt, hgt * c.initialVelocity.x, hgt * c.initialVelocity.y, 0.0f};
                }
            region.maxWaveSpeed = ShallowWaterMaxWaveSpeed(region.initialState.data(), region.initialState.size());
            f64 vol = 0.0;
            for (const Math::Vec4& s : region.initialState) vol += s.x;
            region.volume = static_cast<f32>(vol * grid.cellSize * grid.cellSize);
        }
        region.time += std::max(seconds, 0.0f);
        region.params.manning = std::max(c.bedRoughness, 0.0f);
        region.params.openEdges = (c.openPosX ? kShallowEdgePosX : 0u) | (c.openNegX ? kShallowEdgeNegX : 0u) |
                                  (c.openPosZ ? kShallowEdgePosZ : 0u) | (c.openNegZ ? kShallowEdgeNegZ : 0u);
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
        if (ShapeOf(c) == ShallowWaterShape::River && c.riverFlow > 0.0f) {
            const Math::Vec3 a = tf.position + c.splinePoints.front();
            const Math::Vec3 a1 = tf.position + c.splinePoints[1];
            const Math::Vec3 b = tf.position + c.splinePoints.back();
            const f32 hw = 0.5f * std::max(c.width, 0.2f);
            Math::Vec2 dir{a1.x - a.x, a1.z - a.z};
            const f32 len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            dir = len > 1e-4f ? Math::Vec2{dir.x / len, dir.y / len} : Math::Vec2{1.0f, 0.0f};
            ShallowWaterSource in;
            in.centre = {a.x, a.z};
            in.halfExtents = {std::max(0.5f * hw, dx), std::max(0.5f * hw, dx)};
            in.rate = c.riverFlow;
            const f32 speed = std::clamp(c.riverFlow / std::max(c.width * std::max(c.depth, 0.2f), 0.05f), 0.2f, 4.0f);
            in.velocity = {dir.x * speed, dir.y * speed};
            in.axis = dir;
            region.sources.push_back(in);
            ShallowWaterSource out;
            out.centre = {b.x, b.z};
            out.halfExtents = {std::max(0.6f * hw, dx), std::max(0.6f * hw, dx)};
            out.rate = 6.0f;
            out.drain = true;
            region.sources.push_back(out);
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
    m_regions = std::move(next);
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
