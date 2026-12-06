#pragma once

#include <array>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// Wave spectrum of the fluid ocean (FluidOceanComponent). Generated once per
// setting change on the CPU and shared by the renderer (GPU FFT cascades, fed
// through RHI OceanView) and the CPU ocean surface used for buoyancy, so what
// floats rides exactly the waves that are drawn.
namespace Luma::Fluid {

inline constexpr u32 kOceanCascades = 4;
inline constexpr u32 kOceanResolution = 256;
// Patch sizes (m). 800 m resolves long swell; each cascade owns the wave
// numbers from 6 waves per its own patch up to 6 waves per the next patch.
inline constexpr std::array<f32, kOceanCascades> kOceanCascadeLengths{800.0f, 37.0f, 7.3f, 1.9f};

struct FluidOceanComponent;

struct OceanSpectrumSettings {
    f32 windSpeed = 10.0f;               // m/s at 10 m
    Math::Vec2 windDirection{1.0f, 0.0f};
    f32 amplitudeScale = 1.0f;
    f32 fetch = 300000.0f;               // m
    f32 peakEnhancement = 3.3f;          // JONSWAP gamma
    f32 spreadExponent = 2.0f;           // cos^n spreading
    f32 crossWaves = 0.1f;               // omnidirectional energy fraction
    f32 swellHeight = 0.0f;              // m (significant)
    f32 swellPeriod = 12.0f;             // s
    Math::Vec2 swellDirection{1.0f, 0.0f};
    f32 depth = 0.0f;                    // m, 0 = deep water
    f32 detailCutoff = 0.005f;           // m
    u32 seed = 0;
};

// Settings of an ocean component (clamped to the supported ranges).
OceanSpectrumSettings SpectrumSettingsFrom(const FluidOceanComponent& ocean);

// Hash of every input of the spectrum (never 0).
u64 OceanSpectrumKey(const OceanSpectrumSettings& settings);

// Angular frequency of a wave of wave number k (rad/m): w^2 = g k tanh(k depth),
// deep water when depth <= 0.
f32 OceanDispersion(f32 k, f32 depth);

// Initial spectrum h0 for every cascade: kOceanCascades x N x N entries of 4
// floats (h0(k).re, h0(k).im, conj(h0(-k)).re, conj(h0(-k)).im), row-major
// [cascade][y][x]; index n is wave number (n - N/2) * 2 pi / L.
// JONSWAP wind sea (Hasselmann et al. 1973) with cos^n spreading, plus an
// optional narrow swell; h0 = (xi_r + i xi_i) / sqrt(2) * sqrt(2 S(k) dk^2)
// (Tessendorf 2001, "Simulating Ocean Water").
void GenerateOceanSpectrum(const OceanSpectrumSettings& settings, std::vector<f32>& out);

}  // namespace Luma::Fluid
