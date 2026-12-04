// Random, noise and easing — completion bindings.
//
// Real implementations (no placeholders): seeded uniform distributions on a
// stream value, classic Perlin gradient noise, 3D simplex noise, Voronoi F1
// with cell ids, and fractal Brownian motion over simplex. Curve/Gradient
// sampling nodes are excluded here: they read a CurveRef/GradientRef asset and
// no curve asset type exists in the engine yet.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>

#include "BindingHelpers.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

// --- Seeded permutation table for noise -------------------------------------

struct PermTable {
    std::array<u8, 512> p{};
    u64 seed = ~0ull;
};

const PermTable& TableFor(u64 seed) {
    static thread_local PermTable cache;
    if (cache.seed != seed) {
        std::array<u8, 256> base{};
        for (u32 i = 0; i < 256; ++i) base[i] = static_cast<u8>(i);
        std::mt19937 rng(static_cast<u32>(seed ^ (seed >> 32)));
        std::shuffle(base.begin(), base.end(), rng);
        for (u32 i = 0; i < 512; ++i) cache.p[i] = base[i & 255u];
        cache.seed = seed;
    }
    return cache;
}

inline f32 Fade(f32 t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
inline f32 Grad2(u32 hash, f32 x, f32 y) {
    switch (hash & 7u) {
        case 0: return x + y;
        case 1: return -x + y;
        case 2: return x - y;
        case 3: return -x - y;
        case 4: return x;
        case 5: return -x;
        case 6: return y;
        default: return -y;
    }
}

f32 Perlin2D(f32 x, f32 y, u64 seed) {
    const PermTable& t = TableFor(seed);
    const f32 xf = std::floor(x);
    const f32 yf = std::floor(y);
    const u32 xi = static_cast<u32>(static_cast<i32>(xf)) & 255u;
    const u32 yi = static_cast<u32>(static_cast<i32>(yf)) & 255u;
    const f32 fx = x - xf;
    const f32 fy = y - yf;

    const u32 aa = t.p[t.p[xi] + yi];
    const u32 ab = t.p[t.p[xi] + yi + 1u];
    const u32 ba = t.p[t.p[xi + 1u] + yi];
    const u32 bb = t.p[t.p[xi + 1u] + yi + 1u];

    const f32 u = Fade(fx);
    const f32 v = Fade(fy);
    const f32 x1 = Grad2(aa, fx, fy) + u * (Grad2(ba, fx - 1.0f, fy) - Grad2(aa, fx, fy));
    const f32 x2 = Grad2(ab, fx, fy - 1.0f) +
                   u * (Grad2(bb, fx - 1.0f, fy - 1.0f) - Grad2(ab, fx, fy - 1.0f));
    return x1 + v * (x2 - x1);
}

// 3D simplex noise (Gustavson's formulation) over the seeded permutation.
f32 Simplex3D(f32 x, f32 y, f32 z, u64 seed) {
    const PermTable& t = TableFor(seed);
    constexpr f32 F3 = 1.0f / 3.0f;
    constexpr f32 G3 = 1.0f / 6.0f;

    f32 s = (x + y + z) * F3;
    i32 i = static_cast<i32>(std::floor(x + s));
    i32 j = static_cast<i32>(std::floor(y + s));
    i32 k = static_cast<i32>(std::floor(z + s));
    f32 tt = static_cast<f32>(i + j + k) * G3;
    f32 x0 = x - (static_cast<f32>(i) - tt);
    f32 y0 = y - (static_cast<f32>(j) - tt);
    f32 z0 = z - (static_cast<f32>(k) - tt);

    i32 i1 = 0, j1 = 0, k1 = 0;
    i32 i2 = 0, j2 = 0, k2 = 0;
    if (x0 >= y0) {
        if (y0 >= z0)      { i1 = 1; i2 = 1; j2 = 1; }
        else if (x0 >= z0) { i1 = 1; i2 = 1; k2 = 1; }
        else               { k1 = 1; i2 = 1; k2 = 1; }
    } else {
        if (y0 < z0)       { k1 = 1; j2 = 1; k2 = 1; }
        else if (x0 < z0)  { j1 = 1; j2 = 1; k2 = 1; }
        else               { j1 = 1; i2 = 1; j2 = 1; }
    }

    f32 x1 = x0 - static_cast<f32>(i1) + G3;
    f32 y1 = y0 - static_cast<f32>(j1) + G3;
    f32 z1 = z0 - static_cast<f32>(k1) + G3;
    f32 x2 = x0 - static_cast<f32>(i2) + 2.0f * G3;
    f32 y2 = y0 - static_cast<f32>(j2) + 2.0f * G3;
    f32 z2 = z0 - static_cast<f32>(k2) + 2.0f * G3;
    f32 x3 = x0 - 1.0f + 3.0f * G3;
    f32 y3 = y0 - 1.0f + 3.0f * G3;
    f32 z3 = z0 - 1.0f + 3.0f * G3;

    auto corner = [&](f32 cx, f32 cy, f32 cz, u8 gi) -> f32 {
        f32 sum = 0.5f - cx * cx - cy * cy - cz * cz;
        if (sum < 0.0f) return 0.0f;
        sum *= sum;
        const f32 gx = static_cast<f32>((gi & 15u) < 8 ? 1 : -1);
        const f32 gy = static_cast<f32>((gi & 3u) < 2 ? 1 : -1);
        const f32 gz = static_cast<f32>((gi & 1u) == 0 ? 1 : -1);
        return sum * sum * (gx * cx + gy * cy + gz * cz);
    };

    const u32 gi0 = t.p[(i & 255) + t.p[(j & 255) + t.p[k & 255]]] % 16u;
    const u32 gi1 = t.p[(i + i1) & 255];
    const u32 gi2 = t.p[(i + i2) & 255];
    const u32 gi3 = t.p[(i + 1) & 255];
    const u32 gj1 = t.p[((j + j1) & 255) + gi1];
    const u32 gj2 = t.p[((j + j2) & 255) + gi2];
    const u32 gj3 = t.p[((j + 1) & 255) + gi3];
    const u32 g1 = t.p[((k + k1) & 255) + gj1] % 16u;
    const u32 g2 = t.p[((k + k2) & 255) + gj2] % 16u;
    const u32 g3 = t.p[((k + 1) & 255) + gj3] % 16u;

    f32 n = corner(x0, y0, z0, static_cast<u8>(gi0)) +
            corner(x1, y1, z1, static_cast<u8>(g1)) +
            corner(x2, y2, z2, static_cast<u8>(g2)) +
            corner(x3, y3, z3, static_cast<u8>(g3));
    return 32.0f * n;
}

u32 Hash2(i32 x, i32 y, u64 seed) {
    u64 h = static_cast<u64>(static_cast<u32>(x)) * 0x9E3779B97F4A7C15ull;
    h ^= static_cast<u64>(static_cast<u32>(y)) * 0xC2B2AE3D27D4EB4Full;
    h ^= seed + 0x165667B19E3779F9ull;
    h ^= h >> 29;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 32;
    return static_cast<u32>(h);
}

}  // namespace

void RegisterRandomNoiseBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.random_noise_curves_and_easing.random_unit_vector",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             std::mt19937_64 rng(static_cast<u64>(GetIn(in, "Stream").AsInt(1337)));
             std::uniform_real_distribution<f64> dist(0.0, 1.0);
             f64 u = dist(rng) * 2.0 - 1.0;
             f64 theta = dist(rng) * 6.283185307179586;
             f64 r = std::sqrt(std::max(0.0, 1.0 - u * u));
             out["Direction"] = RuntimeValue(
                 Math::Vec3{static_cast<f32>(r * std::cos(theta)), static_cast<f32>(u),
                            static_cast<f32>(r * std::sin(theta))});
             out["Next"] = RuntimeValue(static_cast<i64>(rng()));
             return Ok("");
         });

    bind("xg.random_noise_curves_and_easing.random_point_in_sphere",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             std::mt19937_64 rng(static_cast<u64>(GetIn(in, "Stream").AsInt(1337)));
             std::uniform_real_distribution<f64> dist(0.0, 1.0);
             f64 u = dist(rng) * 2.0 - 1.0;
             f64 theta = dist(rng) * 6.283185307179586;
             f64 radial = std::cbrt(dist(rng));
             f64 r = std::sqrt(std::max(0.0, 1.0 - u * u)) * radial;
             f64 radius = GetIn(in, "Radius").AsFloat(1.0);
             Math::Vec3 center = GetIn(in, "Center").AsVec3();
             out["Point"] = RuntimeValue(
                 Math::Vec3{center.x + static_cast<f32>(r * std::cos(theta) * radius),
                            center.y + static_cast<f32>(u * radial * radius),
                            center.z + static_cast<f32>(r * std::sin(theta) * radius)});
             out["Next"] = RuntimeValue(static_cast<i64>(rng()));
             return Ok("");
         });

    bind("xg.random_noise_curves_and_easing.weighted_random_choice",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const RuntimeValue itemsValue = GetIn(in, "Items");
             const RuntimeValue weightsValue = GetIn(in, "Weights");
             const auto* items = std::get_if<RuntimeArray>(&itemsValue.data);
             const auto* weights = std::get_if<RuntimeArray>(&weightsValue.data);
             if (!items || !weights || items->empty() || items->size() != weights->size()) {
                 return ctx.Fail(node,
                                 "Weighted Random Choice requires matching non-empty Items and "
                                 "Weights arrays.",
                                 "XG_BAD_WEIGHTS");
             }
             f64 total = 0.0;
             for (const RuntimeValue& w : *weights) {
                 f64 value = w.AsFloat(0.0);
                 if (value < 0.0) {
                     return ctx.Fail(node, "Weights must be non-negative.", "XG_BAD_WEIGHTS");
                 }
                 total += value;
             }
             if (total <= 0.0) {
                 return ctx.Fail(node, "Weights must sum to a positive value.", "XG_BAD_WEIGHTS");
             }
             std::mt19937_64 rng(static_cast<u64>(GetIn(in, "Stream").AsInt(1337)));
             std::uniform_real_distribution<f64> dist(0.0, total);
             f64 pick = dist(rng);
             f64 running = 0.0;
             usize chosen = items->size() - 1;
             for (usize i = 0; i < weights->size(); ++i) {
                 running += (*weights)[i].AsFloat(0.0);
                 if (pick <= running) {
                     chosen = i;
                     break;
                 }
             }
             out["Value"] = (*items)[chosen];
             out["Index"] = RuntimeValue(static_cast<i64>(chosen));
             out["Next"] = RuntimeValue(static_cast<i64>(rng()));
             return Ok("");
         });

    bind("xg.random_noise_curves_and_easing.perlin_noise_2d",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Math::Vec2 xy = GetIn(in, "XY").AsVec2();
             u64 seed = static_cast<u64>(GetIn(in, "Seed").AsInt(0));
             f32 frequency = 1.0f;
             i32 octaves = 1;
             f32 persistence = 0.5f;
             if (const auto* p = Prop(node, "Frequency")) frequency = static_cast<f32>(p->AsFloat(1.0));
             if (const auto* p = Prop(node, "Octaves")) octaves = static_cast<i32>(p->AsInt(1));
             if (const auto* p = Prop(node, "Persistence")) {
                 persistence = static_cast<f32>(p->AsFloat(0.5));
             }
             octaves = std::clamp(octaves, 1, 12);
             f32 amplitude = 1.0f;
             f32 sum = 0.0f;
             f32 norm = 0.0f;
             f32 freq = frequency;
             for (i32 o = 0; o < octaves; ++o) {
                 sum += Perlin2D(xy.x * freq, xy.y * freq, seed + static_cast<u64>(o) * 7919ull) *
                        amplitude;
                 norm += amplitude;
                 amplitude *= persistence;
                 freq *= 2.0f;
             }
             out["Value"] = RuntimeValue(norm > 0.0f ? sum / norm : 0.0f);
             return Ok("");
         });

    bind("xg.random_noise_curves_and_easing.simplex_noise_3d",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Math::Vec3 p = GetIn(in, "Position").AsVec3();
             u64 seed = static_cast<u64>(GetIn(in, "Seed").AsInt(0));
             f32 frequency = 1.0f;
             i32 octaves = 1;
             if (const auto* f = Prop(node, "Frequency")) frequency = static_cast<f32>(f->AsFloat(1.0));
             if (const auto* o = Prop(node, "Octaves")) octaves = static_cast<i32>(o->AsInt(1));
             octaves = std::clamp(octaves, 1, 12);
             f32 amplitude = 1.0f;
             f32 sum = 0.0f;
             f32 norm = 0.0f;
             f32 freq = frequency;
             for (i32 i = 0; i < octaves; ++i) {
                 sum += Simplex3D(p.x * freq, p.y * freq, p.z * freq,
                                  seed + static_cast<u64>(i) * 6151ull) * amplitude;
                 norm += amplitude;
                 amplitude *= 0.5f;
                 freq *= 2.0f;
             }
             out["Value"] = RuntimeValue(norm > 0.0f ? sum / norm : 0.0f);
             return Ok("");
         });

    bind("xg.random_noise_curves_and_easing.voronoi_noise_2d",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             Math::Vec2 xy = GetIn(in, "XY").AsVec2();
             u64 seed = static_cast<u64>(GetIn(in, "Seed").AsInt(0));
             f32 fx = std::floor(xy.x);
             f32 fy = std::floor(xy.y);
             i32 cx = static_cast<i32>(fx);
             i32 cy = static_cast<i32>(fy);
             f32 best = 1e30f;
             i64 bestId = 0;
             for (i32 oy = -1; oy <= 1; ++oy) {
                 for (i32 ox = -1; ox <= 1; ++ox) {
                     i32 gx = cx + ox;
                     i32 gy = cy + oy;
                     u32 h = Hash2(gx, gy, seed);
                     f32 px = static_cast<f32>(gx) + (static_cast<f32>(h & 0xFFFFu) / 65535.0f);
                     f32 py = static_cast<f32>(gy) +
                              (static_cast<f32>((h >> 16) & 0xFFFFu) / 65535.0f);
                     f32 dx = px - xy.x;
                     f32 dy = py - xy.y;
                     f32 d = std::sqrt(dx * dx + dy * dy);
                     if (d < best) {
                         best = d;
                         bestId = static_cast<i64>(h);
                     }
                 }
             }
             out["Distance"] = RuntimeValue(best);
             out["CellId"] = RuntimeValue(bestId);
             return Ok("");
         });

    bind("xg.random_noise_curves_and_easing.fractal_brownian_motion",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Math::Vec3 p = GetIn(in, "Position").AsVec3();
             u64 seed = static_cast<u64>(GetIn(in, "Seed").AsInt(0));
             i32 octaves = 5;
             f32 gain = 0.5f;
             f32 lacunarity = 2.0f;
             if (const auto* o = Prop(node, "Octaves")) octaves = static_cast<i32>(o->AsInt(5));
             if (const auto* g = Prop(node, "Gain")) gain = static_cast<f32>(g->AsFloat(0.5));
             if (const auto* l = Prop(node, "Lacunarity")) {
                 lacunarity = static_cast<f32>(l->AsFloat(2.0));
             }
             octaves = std::clamp(octaves, 1, 12);
             f32 amplitude = 1.0f;
             f32 frequency = 1.0f;
             f32 sum = 0.0f;
             f32 norm = 0.0f;
             for (i32 i = 0; i < octaves; ++i) {
                 sum += Simplex3D(p.x * frequency, p.y * frequency, p.z * frequency,
                                  seed + static_cast<u64>(i) * 5741ull) * amplitude;
                 norm += amplitude;
                 amplitude *= gain;
                 frequency *= lacunarity;
             }
             out["Value"] = RuntimeValue(norm > 0.0f ? sum / norm : 0.0f);
             return Ok("");
         });
}

}  // namespace Luma::XGraph
