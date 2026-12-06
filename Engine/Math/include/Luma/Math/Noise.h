#pragma once

#include <cmath>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// Procedural noise for Luma: Ken Perlin's "improved" 3D gradient noise and a
// divergence-free 3D curl-noise field built from it. Curl noise is the standard
// turbulence primitive for volumetric VFX (smoke, fire, dust): because it is the
// curl of a vector potential it is incompressible, so particles swirl and fold
// without converging to sinks or diverging from sources — the characteristic
// look the old axis-aligned sin/cos field could not produce.
//
// Header-only to match the INTERFACE Math module. Reusable by LumeX, Fluid,
// Terrain and vector-field baking.

namespace Luma::Math {
namespace detail {

// Perlin's reference permutation table, duplicated to 512 to avoid index wrap.
inline const int* PerlinPermutation() {
    static const int kBase[256] = {
        151, 160, 137, 91,  90,  15,  131, 13,  201, 95,  96,  53,  194, 233, 7,   225,
        140, 36,  103, 30,  69,  142, 8,   99,  37,  240, 21,  10,  23,  190, 6,   148,
        247, 120, 234, 75,  0,   26,  197, 62,  94,  252, 219, 203, 117, 35,  11,  32,
        57,  177, 33,  88,  237, 149, 56,  87,  174, 20,  125, 136, 171, 168, 68,  175,
        74,  165, 71,  134, 139, 48,  27,  166, 77,  146, 158, 231, 83,  111, 229, 122,
        60,  211, 133, 230, 220, 105, 92,  41,  55,  46,  245, 40,  244, 102, 143, 54,
        65,  25,  63,  161, 1,   216, 80,  73,  209, 76,  132, 187, 208, 89,  18,  169,
        200, 196, 135, 130, 116, 188, 159, 86,  164, 100, 109, 198, 173, 186, 3,   64,
        52,  217, 226, 250, 124, 123, 5,   202, 38,  147, 118, 126, 255, 82,  85,  212,
        207, 206, 59,  227, 47,  16,  58,  17,  182, 189, 28,  42,  223, 183, 170, 213,
        119, 248, 152, 2,   44,  154, 163, 70,  221, 153, 101, 155, 167, 43,  172, 9,
        129, 22,  39,  253, 19,  98,  108, 110, 79,  113, 224, 232, 178, 185, 112, 104,
        218, 246, 97,  228, 251, 34,  242, 193, 238, 210, 144, 12,  191, 179, 162, 241,
        81,  51,  145, 235, 249, 14,  239, 107, 49,  192, 214, 31,  181, 199, 106, 157,
        184, 84,  204, 176, 115, 121, 50,  45,  127, 4,   150, 254, 138, 236, 205, 93,
        222, 114, 67,  29,  24,  72,  243, 141, 128, 195, 78,  66,  215, 61,  156, 180,
    };
    static int perm[512];
    static bool init = false;
    if (!init) {
        for (int i = 0; i < 256; ++i) {
            perm[i] = kBase[i];
            perm[i + 256] = kBase[i];
        }
        init = true;
    }
    return perm;
}

inline f32 PerlinFade(f32 t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
inline f32 PerlinLerp(f32 a, f32 b, f32 t) { return a + t * (b - a); }

inline f32 PerlinGrad(int hash, f32 x, f32 y, f32 z) {
    const int h = hash & 15;
    const f32 u = h < 8 ? x : y;
    const f32 v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
    return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}

}  // namespace detail

// Perlin improved 3D gradient noise. Output is roughly in [-1, 1] and smoothly
// continuous (C1); integer lattice points evaluate to 0.
inline f32 PerlinNoise3(const Vec3& P) {
    const int* p = detail::PerlinPermutation();
    const f32 fx = std::floor(P.x), fy = std::floor(P.y), fz = std::floor(P.z);
    const int X = static_cast<int>(fx) & 255;
    const int Y = static_cast<int>(fy) & 255;
    const int Z = static_cast<int>(fz) & 255;
    const f32 x = P.x - fx, y = P.y - fy, z = P.z - fz;
    const f32 u = detail::PerlinFade(x), v = detail::PerlinFade(y), w = detail::PerlinFade(z);

    const int A = p[X] + Y, AA = p[A] + Z, AB = p[A + 1] + Z;
    const int B = p[X + 1] + Y, BA = p[B] + Z, BB = p[B + 1] + Z;

    using detail::PerlinGrad;
    using detail::PerlinLerp;
    return PerlinLerp(
        PerlinLerp(PerlinLerp(PerlinGrad(p[AA], x, y, z), PerlinGrad(p[BA], x - 1, y, z), u),
                   PerlinLerp(PerlinGrad(p[AB], x, y - 1, z), PerlinGrad(p[BB], x - 1, y - 1, z), u), v),
        PerlinLerp(
            PerlinLerp(PerlinGrad(p[AA + 1], x, y, z - 1), PerlinGrad(p[BA + 1], x - 1, y, z - 1), u),
            PerlinLerp(PerlinGrad(p[AB + 1], x, y - 1, z - 1), PerlinGrad(p[BB + 1], x - 1, y - 1, z - 1),
                       u),
            v),
        w);
}

// Divergence-free 3D curl noise: curl of a vector potential whose three
// components are decorrelated Perlin fields (large fixed offsets). Computed by
// central differences; the analytic divergence of a curl is zero, so the result
// is incompressible up to the O(eps^2) finite-difference error. Components are
// O(1) in magnitude.
inline Vec3 CurlNoise3(const Vec3& p) {
    constexpr f32 eps = 1.0e-2f;
    const Vec3 o1{0.0f, 0.0f, 0.0f};
    const Vec3 o2{31.416f, 47.853f, 12.793f};
    const Vec3 o3{-17.21f, 8.44f, -29.6f};

    auto potX = [&](const Vec3& q) { return PerlinNoise3(q + o1); };
    auto potY = [&](const Vec3& q) { return PerlinNoise3(q + o2); };
    auto potZ = [&](const Vec3& q) { return PerlinNoise3(q + o3); };

    const Vec3 dx{eps, 0.0f, 0.0f}, dy{0.0f, eps, 0.0f}, dz{0.0f, 0.0f, eps};

    const f32 dPz_dy = potZ(p + dy) - potZ(p - dy);
    const f32 dPy_dz = potY(p + dz) - potY(p - dz);
    const f32 dPx_dz = potX(p + dz) - potX(p - dz);
    const f32 dPz_dx = potZ(p + dx) - potZ(p - dx);
    const f32 dPy_dx = potY(p + dx) - potY(p - dx);
    const f32 dPx_dy = potX(p + dy) - potX(p - dy);

    const f32 inv = 1.0f / (2.0f * eps);
    return Vec3{(dPz_dy - dPy_dz) * inv, (dPx_dz - dPz_dx) * inv, (dPy_dx - dPx_dy) * inv};
}

// Fractal (multi-octave) curl noise. The sum of divergence-free fields is still
// divergence-free, so layering octaves adds fine turbulent detail while keeping
// incompressibility. octaves >= 1; each octave doubles frequency and halves
// amplitude (lacunarity 2, gain 0.5).
inline Vec3 CurlNoiseFbm3(const Vec3& p, u32 octaves) {
    Vec3 sum{0.0f, 0.0f, 0.0f};
    f32 freq = 1.0f;
    f32 amp = 1.0f;
    const u32 n = octaves == 0 ? 1u : octaves;
    for (u32 o = 0; o < n; ++o) {
        sum = sum + CurlNoise3(p * freq) * amp;
        freq *= 2.0f;
        amp *= 0.5f;
    }
    return sum;
}

}  // namespace Luma::Math
