#pragma once

#include <array>
#include <complex>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// CPU evaluation of the fluid ocean surface for gameplay and physics
// (buoyancy). Uses the same initial spectrum as the GPU cascades
// (OceanSpectrum.h): the central kResolution^2 wave numbers of the first
// kCascades cascades are evolved and inverse-FFT'd to height + horizontal
// displacement. Waves shorter than about two of the finest cascade's texels
// and the ~2 m ripple cascade are left out (irrelevant for floating bodies).
namespace Luma::Fluid {

class OceanSurface {
public:
    static constexpr u32 kResolution = 128;
    static constexpr u32 kCascades = 3;

    // h0: the full spectrum from GenerateOceanSpectrum. depth: m (0 = deep).
    void SetSpectrum(const std::vector<f32>& h0, f32 depth);
    // Evolves the spectrum to `time` (s) and rebuilds the displacement grids.
    void Evaluate(f32 time, f32 choppiness);
    [[nodiscard]] bool Valid() const { return m_evaluated; }

    // Displacement (choppy dx, height, choppy dz) of the surface point whose
    // undisplaced position is (x, z), matching what the renderer draws.
    [[nodiscard]] Math::Vec3 Displacement(f32 x, f32 z) const;
    // Height above the still level of the surface at world (x, z): inverts the
    // horizontal displacement (fixed-point iteration).
    [[nodiscard]] f32 HeightAt(f32 x, f32 z) const;
    // Velocity of the water at the surface above world (x, z) (orbital
    // motion: the change of the surface displacement since the previous
    // Evaluate). Zero until two evaluations exist.
    [[nodiscard]] Math::Vec3 VelocityAt(f32 x, f32 z) const;

private:
    using Complex = std::complex<f32>;
    using Grids = std::array<std::vector<Math::Vec3>, 3>;
    [[nodiscard]] Math::Vec3 Sample(const Grids& grids, f32 x, f32 z) const;
    [[nodiscard]] Math::Vec2 SurfacePoint(f32 x, f32 z) const;  // undisplaced point under (x, z)
    void InverseFFT2D(std::vector<Complex>& data);

    std::vector<f32> m_h0;  // [cascade][y][x][4], kResolution^2 per cascade
    Grids m_displacement, m_previous;
    f32 m_time = 0.0f, m_previousTime = 0.0f;
    bool m_hasPrevious = false;
    std::vector<Complex> m_a, m_b, m_line;
    std::vector<u32> m_bitReverse;
    std::vector<Complex> m_twiddle;
    f32 m_depth = 0.0f;
    bool m_hasSpectrum = false;
    bool m_evaluated = false;
};

}  // namespace Luma::Fluid
