#include "Luma/Terrain/TerrainBrush.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Luma::Terrain {
namespace {

f32 Smoothstep01(f32 a, f32 b, f32 x) {
    if (std::abs(b - a) < 1e-6f) return x < a ? 0.0f : 1.0f;
    const f32 t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Deterministic lattice hash -> [-1, 1].
f32 Hash2(i32 ix, i32 iy, u32 seed) {
    u32 h = seed + 0x9E3779B9u;
    h ^= static_cast<u32>(ix) * 0x85EBCA6Bu;
    h ^= static_cast<u32>(iy) * 0xC2B2AE35u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return (static_cast<f32>(h & 0xFFFFu) / 65535.0f) * 2.0f - 1.0f;
}

// Bilinear value noise in [-1, 1] at a world sample point.
f32 ValueNoise(f32 x, f32 y, u32 seed) {
    const f32 fx = std::floor(x), fy = std::floor(y);
    const i32 ix = static_cast<i32>(fx), iy = static_cast<i32>(fy);
    const f32 tx = x - fx, ty = y - fy;
    const f32 sx = tx * tx * (3.0f - 2.0f * tx);
    const f32 sy = ty * ty * (3.0f - 2.0f * ty);
    const f32 n00 = Hash2(ix, iy, seed), n10 = Hash2(ix + 1, iy, seed);
    const f32 n01 = Hash2(ix, iy + 1, seed), n11 = Hash2(ix + 1, iy + 1, seed);
    const f32 a = n00 + (n10 - n00) * sx;
    const f32 b = n01 + (n11 - n01) * sx;
    return a + (b - a) * sy;
}

}  // namespace

f32 BrushWeight(f32 dist, f32 radius, f32 falloff, BrushFalloffType type) {
    if (radius <= 0.0f) return 0.0f;
    const f32 t = dist / radius;
    if (t >= 1.0f) return 0.0f;
    const f32 inner = std::clamp(1.0f - falloff, 0.0f, 1.0f);
    if (t <= inner) return 1.0f;
    // u: 0 at the inner (full-strength) edge -> 1 at the brush edge.
    const f32 u = inner >= 1.0f ? 1.0f : std::clamp((t - inner) / (1.0f - inner), 0.0f, 1.0f);
    switch (type) {
        case BrushFalloffType::Linear: return 1.0f - u;
        case BrushFalloffType::Spherical: return std::sqrt(std::max(1.0f - u * u, 0.0f));
        case BrushFalloffType::Tip: return 1.0f - std::sqrt(std::max(1.0f - (1.0f - u) * (1.0f - u), 0.0f));
        case BrushFalloffType::Smooth: break;
    }
    return 1.0f - Smoothstep01(0.0f, 1.0f, u);
}

namespace {

// Vertex grid rectangle that the brush can reach (inclusive), clamped to bounds.
struct GridRect { u32 x0, x1, y0, y1; bool valid; };
GridRect BrushRect(const TerrainData& t, const Math::Vec2& centre, f32 radius) {
    const TerrainConfig& c = t.Config();
    const f32 gxc = (centre.x + c.ExtentX() * 0.5f) / c.quadSize;
    const f32 gyc = (centre.y + c.ExtentY() * 0.5f) / c.quadSize;
    const f32 gr = radius / c.quadSize + 1.0f;
    const i32 lox = static_cast<i32>(std::floor(gxc - gr));
    const i32 hix = static_cast<i32>(std::ceil(gxc + gr));
    const i32 loy = static_cast<i32>(std::floor(gyc - gr));
    const i32 hiy = static_cast<i32>(std::ceil(gyc + gr));
    GridRect r;
    r.x0 = static_cast<u32>(std::max(0, lox));
    r.y0 = static_cast<u32>(std::max(0, loy));
    r.x1 = static_cast<u32>(std::clamp<i32>(hix, 0, static_cast<i32>(c.VertsX()) - 1));
    r.y1 = static_cast<u32>(std::clamp<i32>(hiy, 0, static_cast<i32>(c.VertsY()) - 1));
    r.valid = lox <= static_cast<i32>(c.VertsX()) - 1 && hix >= 0 &&
              loy <= static_cast<i32>(c.VertsY()) - 1 && hiy >= 0;
    return r;
}

}  // namespace

namespace {

// Thermal erosion: wherever a vertex stands above its lowest 4-neighbour by
// more than the talus (the height a slope of `talusDeg` rises over one quad),
// part of the excess slides down onto that neighbour. Mass is conserved:
// what leaves one vertex lands on another (inside or just outside the brush).
u32 ApplyErosion(TerrainData& terrain, const SculptBrush& b, const GridRect& r) {
    const TerrainConfig& c = terrain.Config();
    const u32 ex0 = r.x0 > 0 ? r.x0 - 1 : 0, ey0 = r.y0 > 0 ? r.y0 - 1 : 0;
    const u32 ex1 = std::min(r.x1 + 1, c.VertsX() - 1), ey1 = std::min(r.y1 + 1, c.VertsY() - 1);
    const u32 w = ex1 - ex0 + 1, h = ey1 - ey0 + 1;
    std::vector<f32> delta(static_cast<usize>(w) * h, 0.0f);
    auto at = [&](u32 x, u32 y) -> f32& { return delta[static_cast<usize>(y - ey0) * w + (x - ex0)]; };
    const f32 talus = std::tan(std::clamp(b.erosionTalusDeg, 1.0f, 89.0f) * 0.01745329f) * c.quadSize;
    const f32 rate = std::clamp(b.rate, 0.0f, 1.0f);
    u32 touched = 0;
    for (u32 y = r.y0; y <= r.y1; ++y) {
        for (u32 x = r.x0; x <= r.x1; ++x) {
            const Math::Vec3 p = terrain.VertexPosition(x, y);
            const f32 dx = p.x - b.centre.x, dz = p.z - b.centre.y;
            const f32 bw = BrushWeight(std::sqrt(dx * dx + dz * dz), b.radius, b.falloff, b.falloffType);
            if (bw <= 0.0f) continue;
            const f32 hc = terrain.WorldHeight(x, y);
            u32 lx = x, ly = y;
            f32 lowest = hc;
            const u32 nx[4] = {x > 0 ? x - 1 : x, std::min(x + 1, c.VertsX() - 1), x, x};
            const u32 ny[4] = {y, y, y > 0 ? y - 1 : y, std::min(y + 1, c.VertsY() - 1)};
            for (int k = 0; k < 4; ++k) {
                const f32 hn = terrain.WorldHeight(nx[k], ny[k]);
                if (hn < lowest) { lowest = hn; lx = nx[k]; ly = ny[k]; }
            }
            const f32 excess = hc - lowest - talus;
            if (excess <= 0.0f) continue;
            // Half the excess levels the pair; the rate and brush weight scale it.
            const f32 move = excess * 0.5f * rate * bw;
            at(x, y) -= move;
            at(lx, ly) += move;
            ++touched;
        }
    }
    if (touched == 0) return 0;
    for (u32 y = ey0; y <= ey1; ++y)
        for (u32 x = ex0; x <= ex1; ++x)
            if (const f32 d = at(x, y); d != 0.0f) terrain.SetWorldHeight(x, y, terrain.WorldHeight(x, y) + d);
    terrain.BumpRevision();
    return touched;
}

}  // namespace

u32 ApplySculpt(TerrainData& terrain, const SculptBrush& b) {
    if (!terrain.Valid() || b.radius <= 0.0f) return 0;
    const GridRect r = BrushRect(terrain, b.centre, b.radius);
    if (!r.valid) return 0;
    if (b.mode == SculptMode::Erosion) return ApplyErosion(terrain, b, r);

    // Gather targets first so Smooth/Flatten/Ramp read the pre-stroke surface.
    struct Edit { u32 x, y; f32 h; };
    std::vector<Edit> edits;

    Math::Vec3 rampDir = b.rampEnd - b.rampStart;
    const f32 rampLen2 = rampDir.x * rampDir.x + rampDir.z * rampDir.z;

    for (u32 y = r.y0; y <= r.y1; ++y) {
        for (u32 x = r.x0; x <= r.x1; ++x) {
            const Math::Vec3 p = terrain.VertexPosition(x, y);
            const f32 dx = p.x - b.centre.x, dz = p.z - b.centre.y;
            const f32 dist = std::sqrt(dx * dx + dz * dz);
            const f32 w = BrushWeight(dist, b.radius, b.falloff, b.falloffType);
            if (w <= 0.0f) continue;
            const f32 h = terrain.WorldHeight(x, y);
            f32 nh = h;
            switch (b.mode) {
                case SculptMode::Raise:
                    nh = h + b.amount * w;
                    break;
                case SculptMode::Flatten:
                    nh = h + (b.flattenHeight - h) * std::clamp(b.rate, 0.0f, 1.0f) * w;
                    break;
                case SculptMode::Smooth: {
                    // Low-pass the surface over a kernel that scales with the
                    // brush (a few vertices, capped), so sharp high-frequency
                    // detail is averaged away while the broad shape is kept.
                    // A single-vertex kernel was pure diffusion: held over a
                    // stroke it converged to a plane and read as Flatten.
                    const f32 quad = std::max(terrain.Config().quadSize, 1.0e-4f);
                    const i32 kr = std::clamp(static_cast<i32>(b.radius / quad / 6.0f), 1, 4);
                    const i32 vx = static_cast<i32>(terrain.VertsX()) - 1;
                    const i32 vy = static_cast<i32>(terrain.VertsY()) - 1;
                    f32 sum = 0.0f, wsum = 0.0f;
                    for (i32 ky = -kr; ky <= kr; ++ky) {
                        for (i32 kx = -kr; kx <= kr; ++kx) {
                            const i32 sx = std::clamp(static_cast<i32>(x) + kx, 0, vx);
                            const i32 sy = std::clamp(static_cast<i32>(y) + ky, 0, vy);
                            // Smooth (cone) kernel weight: nearer samples count more.
                            const f32 kd = std::sqrt(static_cast<f32>(kx * kx + ky * ky));
                            const f32 kw = std::max(0.0f, 1.0f - kd / (static_cast<f32>(kr) + 1.0f));
                            sum += terrain.WorldHeight(static_cast<u32>(sx), static_cast<u32>(sy)) * kw;
                            wsum += kw;
                        }
                    }
                    const f32 avg = wsum > 0.0f ? sum / wsum : h;
                    nh = h + (avg - h) * std::clamp(b.rate, 0.0f, 1.0f) * w;
                    break;
                }
                case SculptMode::Noise:
                    nh = h + ValueNoise(p.x * b.noiseScale, p.z * b.noiseScale, b.noiseSeed) *
                                 b.amount * w;
                    break;
                case SculptMode::Ramp: {
                    f32 target = b.rampStart.y;
                    if (rampLen2 > 1e-6f) {
                        const f32 proj = ((p.x - b.rampStart.x) * rampDir.x +
                                          (p.z - b.rampStart.z) * rampDir.z) / rampLen2;
                        target = b.rampStart.y + (b.rampEnd.y - b.rampStart.y) *
                                                     std::clamp(proj, 0.0f, 1.0f);
                    }
                    nh = h + (target - h) * std::clamp(b.rate, 0.0f, 1.0f) * w;
                    break;
                }
                case SculptMode::Erosion:
                    break;  // handled by ApplyErosion
            }
            edits.push_back({x, y, nh});
        }
    }
    for (const Edit& e : edits) terrain.SetWorldHeight(e.x, e.y, e.h);
    if (!edits.empty()) terrain.BumpRevision();
    return static_cast<u32>(edits.size());
}

u32 ApplyPaint(TerrainData& terrain, const PaintBrush& b) {
    if (!terrain.Valid() || b.layer >= terrain.LayerCount() || b.radius <= 0.0f) return 0;
    const GridRect r = BrushRect(terrain, b.centre, b.radius);
    if (!r.valid) return 0;
    const usize layers = terrain.LayerCount();
    u32 touched = 0;

    for (u32 y = r.y0; y <= r.y1; ++y) {
        for (u32 x = r.x0; x <= r.x1; ++x) {
            const Math::Vec3 p = terrain.VertexPosition(x, y);
            const f32 dx = p.x - b.centre.x, dz = p.z - b.centre.y;
            const f32 w = BrushWeight(std::sqrt(dx * dx + dz * dz), b.radius, b.falloff);
            if (w <= 0.0f) continue;

            const f32 delta = std::clamp(b.rate, 0.0f, 1.0f) * w * 255.0f;
            f32 target = static_cast<f32>(terrain.Weight(b.layer, x, y));
            target = b.erase ? target - delta : target + delta;
            terrain.SetWeight(b.layer, x, y, static_cast<u8>(std::clamp(target, 0.0f, 255.0f)));

            // Renormalize this column back to 255 across all layers.
            u32 sum = 0;
            for (usize l = 0; l < layers; ++l) sum += terrain.Weight(l, x, y);
            if (sum == 0) {
                for (usize l = 0; l < layers; ++l)
                    terrain.SetWeight(l, x, y, l == b.layer ? 255 : 0);
            } else {
                u32 assigned = 0;
                usize maxL = 0;
                u32 maxV = 0;
                for (usize l = 0; l < layers; ++l) {
                    const u32 v = static_cast<u32>(std::lround(terrain.Weight(l, x, y) * 255.0 / sum));
                    const u8 cv = static_cast<u8>(std::min<u32>(v, 255));
                    terrain.SetWeight(l, x, y, cv);
                    assigned += cv;
                    if (cv > maxV) { maxV = cv; maxL = l; }
                }
                const i32 fixed = static_cast<i32>(terrain.Weight(maxL, x, y)) + (255 - static_cast<i32>(assigned));
                terrain.SetWeight(maxL, x, y, static_cast<u8>(std::clamp(fixed, 0, 255)));
            }
            ++touched;
        }
    }
    if (touched > 0) terrain.BumpRevision();
    return touched;
}

}  // namespace Luma::Terrain
