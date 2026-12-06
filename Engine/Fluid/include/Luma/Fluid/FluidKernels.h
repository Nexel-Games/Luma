#pragma once

#include <cmath>

#include "Luma/Core/Types.h"

namespace Luma::Fluid {

// Validated SPH smoothing kernels (Müller et al. / Macklin PBF). These exact
// formulas are mirrored in the GPU compute shaders; keep them in sync.
namespace Kernels {

constexpr f32 kPi = 3.14159265358979323846f;

// Poly6 smoothing kernel: W(r) = 315/(64 pi h^9) (h^2 - r^2)^3, r in [0, h].
inline f32 Poly6(f32 r2, f32 h) {
    if (r2 >= h * h) return 0.0f;
    const f32 h2 = h * h;
    const f32 a = (h2 - r2) * (h2 - r2) * (h2 - r2);
    return (315.0f / (64.0f * kPi)) * a / (h * h * h * h * h * h * h * h * h);
}

// Spiky kernel gradient magnitude with direction handled by the caller.
inline f32 SpikyGrad(f32 r, f32 h) {
    if (r <= 0.0f || r >= h) return 0.0f;
    const f32 d = h - r;
    return -45.0f / (kPi * h * h * h * h * h * h) * d * d ;
}

// Viscosity kernel: W_visc(r) = 15/(2 pi h^3) (-r^3/(2h^3) + r^2/h^2 + h/(2r) - 1).
inline f32 Viscosity(f32 r, f32 h) {
    if (r >= h) return 0.0f;
    const f32 safeR = r > 1e-6f ? r : 1e-6f;
    const f32 h2 = h * h;
    const f32 r2 = safeR * safeR;
    const f32 t = (-(safeR * r2) / (2.0f * h * h2)) + (r2 / h2) + (h / (2.0f * safeR)) - 1.0f;
    return 15.0f / (2.0f * kPi * h2 * h) * t;
}

}  // namespace Kernels

}  // namespace Luma::Fluid