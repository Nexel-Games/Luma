#include "Luma/Fluid/Ocean/OceanSpectrum.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "Luma/Fluid/Components/FluidComponents.h"

namespace Luma::Fluid {
namespace {
constexpr f32 kG = 9.81f;
constexpr f32 kPi = 3.14159265358979f;

// Normalisation of cos^n over (-pi/2, pi/2).
f32 SpreadNorm(f32 n) {
    return std::sqrt(kPi) * std::tgamma((n + 1.0f) * 0.5f) / std::tgamma(n * 0.5f + 1.0f);
}

// JONSWAP frequency shape without the alpha g^2 factor.
f32 Shape(f32 omega, f32 peak, f32 gamma) {
    const f32 sigma = omega <= peak ? 0.07f : 0.09f;
    const f32 r = std::exp(-(omega - peak) * (omega - peak) / (2.0f * sigma * sigma * peak * peak));
    return std::pow(omega, -5.0f) * std::exp(-1.25f * std::pow(peak / omega, 4.0f)) * std::pow(gamma, r);
}

Math::Vec2 Direction(f32 degrees) {
    const f32 r = degrees * (kPi / 180.0f);
    return {std::cos(r), std::sin(r)};
}
}  // namespace

OceanSpectrumSettings SpectrumSettingsFrom(const FluidOceanComponent& oc) {
    OceanSpectrumSettings s;
    s.windSpeed = std::clamp(oc.windSpeed, 0.5f, 40.0f);
    s.windDirection = Direction(oc.windDirectionDegrees);
    s.amplitudeScale = std::max(oc.waveHeightScale, 0.0f);
    s.fetch = std::clamp(oc.fetchKm, 0.5f, 2000.0f) * 1000.0f;
    s.peakEnhancement = std::clamp(oc.peakEnhancement, 1.0f, 7.0f);
    s.spreadExponent = std::clamp(oc.directionalSpread, 1.0f, 32.0f);
    s.crossWaves = std::clamp(oc.crossWaves, 0.0f, 1.0f);
    s.swellHeight = std::clamp(oc.swellHeight, 0.0f, 15.0f);
    s.swellPeriod = std::clamp(oc.swellPeriod, 4.0f, 25.0f);
    s.swellDirection = Direction(oc.swellDirectionDegrees);
    s.depth = std::max(oc.waterDepth, 0.0f);
    s.detailCutoff = std::clamp(oc.smallWaveCutoff, 0.001f, 2.0f);
    s.seed = oc.seed;
    return s;
}

u64 OceanSpectrumKey(const OceanSpectrumSettings& v) {
    const f32 values[] = {v.windSpeed, v.windDirection.x, v.windDirection.y, v.amplitudeScale, v.fetch,
                          v.peakEnhancement, v.spreadExponent, v.crossWaves, v.swellHeight, v.swellPeriod,
                          v.swellDirection.x, v.swellDirection.y, v.depth, v.detailCutoff,
                          static_cast<f32>(v.seed)};
    u64 h = 1469598103934665603ull;  // FNV-1a
    const auto* bytes = reinterpret_cast<const unsigned char*>(values);
    for (usize i = 0; i < sizeof(values); ++i) h = (h ^ bytes[i]) * 1099511628211ull;
    return h | 1ull;
}

f32 OceanDispersion(f32 k, f32 depth) {
    return depth > 0.0f ? std::sqrt(kG * k * std::tanh(std::min(k * depth, 20.0f))) : std::sqrt(kG * k);
}

void GenerateOceanSpectrum(const OceanSpectrumSettings& view, std::vector<f32>& outData) {
    constexpr u32 kN = kOceanResolution;
    const f32 U = std::max(view.windSpeed, 0.5f);
    const f32 fetch = std::max(view.fetch, 500.0f);
    const f32 alpha = 0.076f * std::pow(U * U / (fetch * kG), 0.22f);
    const f32 peakOmega = 22.0f * std::pow(kG * kG / (U * fetch), 1.0f / 3.0f);
    const f32 gamma = std::clamp(view.peakEnhancement, 1.0f, 7.0f);
    const f32 windAngle = std::atan2(view.windDirection.y, view.windDirection.x);
    const f32 spreadN = std::clamp(view.spreadExponent, 1.0f, 32.0f);
    const f32 spreadNorm = SpreadNorm(spreadN);
    const f32 cross = std::clamp(view.crossWaves, 0.0f, 1.0f);
    const f32 depth = std::max(view.depth, 0.0f);
    const f32 cutoff2 = view.detailCutoff * view.detailCutoff;
    // Swell: JONSWAP shape (gamma 5) around 2 pi / T, scaled so its variance
    // is Hs^2 / 16, spread narrowly (cos^24) around its own direction.
    const f32 swellOmega = 2.0f * kPi / std::max(view.swellPeriod, 1.0f);
    const f32 swellAngle = std::atan2(view.swellDirection.y, view.swellDirection.x);
    constexpr f32 kSwellSpread = 24.0f;
    const f32 swellSpreadNorm = SpreadNorm(kSwellSpread);
    f32 swellScale = 0.0f;
    if (view.swellHeight > 0.0f) {
        f32 integral = 0.0f;
        for (f32 w = 0.02f; w < 12.0f; w += 0.002f) integral += Shape(w, swellOmega, 5.0f) * 0.002f;
        swellScale = view.swellHeight * view.swellHeight / 16.0f / std::max(integral, 1e-12f);
    }

    std::mt19937 rng(0x0CEA4u ^ (view.seed * 0x9E3779B9u));
    std::normal_distribution<f32> gauss(0.0f, 1.0f);
    std::vector<f32> h0(static_cast<usize>(kN) * kN * 2);
    outData.assign(static_cast<usize>(kOceanCascades) * kN * kN * 4, 0.0f);
    for (u32 c = 0; c < kOceanCascades; ++c) {
        const f32 L = kOceanCascadeLengths[c];
        const f32 dk = 2.0f * kPi / L;
        const f32 kMin = c == 0 ? 0.0f : 2.0f * kPi / kOceanCascadeLengths[c] * 6.0f;
        const f32 kMax = c + 1 < kOceanCascades ? 2.0f * kPi / kOceanCascadeLengths[c + 1] * 6.0f : 1e9f;
        for (u32 y = 0; y < kN; ++y) {
            for (u32 x = 0; x < kN; ++x) {
                const f32 kx = (static_cast<f32>(x) - kN / 2.0f) * dk;
                const f32 kz = (static_cast<f32>(y) - kN / 2.0f) * dk;
                const f32 k = std::sqrt(kx * kx + kz * kz);
                const f32 xr = gauss(rng), xi = gauss(rng);
                f32 amplitude = 0.0f;
                if (k > 1e-6f && k >= kMin && k < kMax) {
                    const f32 omega = OceanDispersion(k, depth);
                    f32 dOmegaDk;
                    if (depth > 0.0f) {
                        const f32 t = std::tanh(std::min(k * depth, 20.0f));
                        dOmegaDk = kG * (t + k * depth * (1.0f - t * t)) / (2.0f * omega);
                    } else {
                        dOmegaDk = kG / (2.0f * omega);
                    }
                    const f32 jonswap = alpha * kG * kG * Shape(omega, peakOmega, gamma);
                    const f32 angle = std::atan2(kz, kx);
                    const f32 cosTheta = std::cos(angle - windAngle);
                    // Mostly downwind, some energy in every direction.
                    const f32 spreading =
                        (1.0f - cross) * (cosTheta > 0.0f ? std::pow(cosTheta, spreadN) / spreadNorm : 0.0f) +
                        cross / (2.0f * kPi);
                    f32 swell = 0.0f;
                    if (swellScale > 0.0f) {
                        const f32 cosSwell = std::cos(angle - swellAngle);
                        if (cosSwell > 0.0f)
                            swell = swellScale * Shape(omega, swellOmega, 5.0f) *
                                    std::pow(cosSwell, kSwellSpread) / swellSpreadNorm;
                    }
                    const f32 capillaryDamping = std::exp(-k * k * cutoff2);
                    const f32 S = (jonswap * spreading + swell) * dOmegaDk / k * capillaryDamping;
                    amplitude = std::sqrt(2.0f * S * dk * dk) * view.amplitudeScale;
                }
                const usize i = (static_cast<usize>(y) * kN + x) * 2;
                h0[i] = xr * amplitude * 0.70710678f;
                h0[i + 1] = xi * amplitude * 0.70710678f;
            }
        }
        for (u32 y = 0; y < kN; ++y) {
            for (u32 x = 0; x < kN; ++x) {
                const usize i = (static_cast<usize>(y) * kN + x) * 2;
                const usize m = (static_cast<usize>((kN - y) % kN) * kN + (kN - x) % kN) * 2;
                f32* e = &outData[((static_cast<usize>(c) * kN + y) * kN + x) * 4];
                e[0] = h0[i];
                e[1] = h0[i + 1];
                e[2] = h0[m];
                e[3] = -h0[m + 1];
            }
        }
    }
}

}  // namespace Luma::Fluid
