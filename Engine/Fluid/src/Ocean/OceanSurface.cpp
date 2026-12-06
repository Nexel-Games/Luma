#include "Luma/Fluid/Ocean/OceanSurface.h"

#include <cmath>

#include "Luma/Fluid/Ocean/OceanSpectrum.h"

namespace Luma::Fluid {
namespace {
constexpr f32 kPi = 3.14159265358979f;
constexpr u32 kM = OceanSurface::kResolution;
}  // namespace

void OceanSurface::SetSpectrum(const std::vector<f32>& h0, f32 depth) {
    constexpr u32 kN = kOceanResolution;
    m_hasSpectrum = h0.size() >= static_cast<usize>(kOceanCascades) * kN * kN * 4;
    m_evaluated = false;
    m_hasPrevious = false;
    if (!m_hasSpectrum) return;
    m_depth = depth;
    m_h0.assign(static_cast<usize>(kCascades) * kM * kM * 4, 0.0f);
    // Central block: local index x' <-> full index x' + (N - M) / 2, the same
    // wave number (x' - M/2) * 2 pi / L. Row/column 0 (the unpaired Nyquist
    // wave number -M/2) stays zero so the fields are real.
    constexpr u32 kOffset = (kN - kM) / 2;
    for (u32 c = 0; c < kCascades; ++c)
        for (u32 y = 1; y < kM; ++y)
            for (u32 x = 1; x < kM; ++x) {
                const f32* src = &h0[((static_cast<usize>(c) * kN + y + kOffset) * kN + x + kOffset) * 4];
                f32* dst = &m_h0[((static_cast<usize>(c) * kM + y) * kM + x) * 4];
                for (int i = 0; i < 4; ++i) dst[i] = src[i];
            }
    if (m_bitReverse.empty()) {
        u32 bits = 0;
        while ((1u << bits) < kM) ++bits;
        m_bitReverse.resize(kM);
        for (u32 i = 0; i < kM; ++i) {
            u32 r = 0;
            for (u32 b = 0; b < bits; ++b) r |= ((i >> b) & 1u) << (bits - 1 - b);
            m_bitReverse[i] = r;
        }
        m_twiddle.resize(kM / 2);
        for (u32 i = 0; i < kM / 2; ++i) {
            const f32 a = 2.0f * kPi * static_cast<f32>(i) / static_cast<f32>(kM);
            m_twiddle[i] = {std::cos(a), std::sin(a)};  // e^{+i...}: synthesis
        }
        m_line.resize(kM);
    }
}

// Unnormalised synthesis sum_k X_k e^{+2 pi i k n / M} over rows then columns
// (radix-2 Cooley-Tukey), as the GPU OceanFFT.comp.
void OceanSurface::InverseFFT2D(std::vector<Complex>& data) {
    auto transform = [&](Complex* line, usize stride) {
        for (u32 i = 0; i < kM; ++i) m_line[m_bitReverse[i]] = line[i * stride];
        for (u32 size = 2; size <= kM; size <<= 1) {
            const u32 half = size / 2, step = kM / size;
            for (u32 start = 0; start < kM; start += size)
                for (u32 j = 0; j < half; ++j) {
                    const Complex t = m_twiddle[j * step] * m_line[start + j + half];
                    const Complex u = m_line[start + j];
                    m_line[start + j] = u + t;
                    m_line[start + j + half] = u - t;
                }
        }
        for (u32 i = 0; i < kM; ++i) line[i * stride] = m_line[i];
    };
    for (u32 y = 0; y < kM; ++y) transform(&data[static_cast<usize>(y) * kM], 1);
    for (u32 x = 0; x < kM; ++x) transform(&data[x], kM);
}

void OceanSurface::Evaluate(f32 time, f32 choppiness) {
    if (!m_hasSpectrum) return;
    m_hasPrevious = m_evaluated && time > m_time;
    if (m_hasPrevious) {
        std::swap(m_previous, m_displacement);
        m_previousTime = m_time;
    }
    m_time = time;
    m_a.resize(static_cast<usize>(kM) * kM);
    m_b.resize(static_cast<usize>(kM) * kM);
    for (u32 c = 0; c < kCascades; ++c) {
        const f32 dk = 2.0f * kPi / kOceanCascadeLengths[c];
        for (u32 y = 0; y < kM; ++y)
            for (u32 x = 0; x < kM; ++x) {
                const usize i = static_cast<usize>(y) * kM + x;
                const f32 kx = (static_cast<f32>(x) - kM / 2.0f) * dk;
                const f32 kz = (static_cast<f32>(y) - kM / 2.0f) * dk;
                const f32 k = std::sqrt(kx * kx + kz * kz);
                if (k < 1e-6f) {
                    m_a[i] = m_b[i] = {};
                    continue;
                }
                const f32* e = &m_h0[(static_cast<usize>(c) * kM * kM + i) * 4];
                const f32 phase = OceanDispersion(k, m_depth) * time;
                const Complex rot{std::cos(phase), std::sin(phase)};
                const Complex h = Complex{e[0], e[1]} * rot + Complex{e[2], e[3]} * std::conj(rot);
                // Dx + i Dz with Dx^ = -i kx/k h, Dz^ = -i kz/k h: h (kz - i kx) / k.
                m_a[i] = h * Complex{kz / k, -kx / k};
                m_b[i] = h;  // Dy
            }
        InverseFFT2D(m_a);
        InverseFFT2D(m_b);
        auto& out = m_displacement[c];
        out.resize(static_cast<usize>(kM) * kM);
        for (u32 y = 0; y < kM; ++y)
            for (u32 x = 0; x < kM; ++x) {
                const usize i = static_cast<usize>(y) * kM + x;
                const f32 s = ((x + y) & 1u) == 0 ? 1.0f : -1.0f;  // centred spectrum
                out[i] = {choppiness * m_a[i].real() * s, m_b[i].real() * s, choppiness * m_a[i].imag() * s};
            }
    }
    m_evaluated = true;
}

Math::Vec3 OceanSurface::Displacement(f32 x, f32 z) const {
    if (!m_evaluated) return {0.0f, 0.0f, 0.0f};
    return Sample(m_displacement, x, z);
}

Math::Vec3 OceanSurface::Sample(const Grids& grids, f32 x, f32 z) const {
    Math::Vec3 sum{0.0f, 0.0f, 0.0f};
    for (u32 c = 0; c < kCascades; ++c) {
        const f32 L = kOceanCascadeLengths[c];
        // The renderer samples the N-texel cascade texture at uv = xz / L,
        // i.e. the field at xz - L / (2N): match it in grid units.
        const f32 offset = static_cast<f32>(kM) / (2.0f * static_cast<f32>(kOceanResolution));
        const f32 u = x / L * static_cast<f32>(kM) - offset;
        const f32 v = z / L * static_cast<f32>(kM) - offset;
        const f32 fu = std::floor(u), fv = std::floor(v);
        const f32 tu = u - fu, tv = v - fv;
        auto wrap = [](f32 i) {
            const i64 m = static_cast<i64>(i) % static_cast<i64>(kM);
            return static_cast<u32>(m < 0 ? m + kM : m);
        };
        const u32 x0 = wrap(fu), x1 = (x0 + 1) % kM, y0 = wrap(fv), y1 = (y0 + 1) % kM;
        const auto& d = grids[c];
        const Math::Vec3 a = d[static_cast<usize>(y0) * kM + x0], b = d[static_cast<usize>(y0) * kM + x1];
        const Math::Vec3 cc = d[static_cast<usize>(y1) * kM + x0], e = d[static_cast<usize>(y1) * kM + x1];
        const Math::Vec3 top = a * (1.0f - tu) + b * tu;
        const Math::Vec3 bottom = cc * (1.0f - tu) + e * tu;
        sum = sum + top * (1.0f - tv) + bottom * tv;
    }
    return sum;
}

Math::Vec2 OceanSurface::SurfacePoint(f32 x, f32 z) const {
    f32 sx = x, sz = z;
    for (int i = 0; i < 4; ++i) {
        const Math::Vec3 d = Displacement(sx, sz);
        sx = x - d.x;
        sz = z - d.z;
    }
    return {sx, sz};
}

f32 OceanSurface::HeightAt(f32 x, f32 z) const {
    if (!m_evaluated) return 0.0f;
    const Math::Vec2 p = SurfacePoint(x, z);
    return Displacement(p.x, p.y).y;
}

Math::Vec3 OceanSurface::VelocityAt(f32 x, f32 z) const {
    if (!m_evaluated || !m_hasPrevious || m_time <= m_previousTime) return {0.0f, 0.0f, 0.0f};
    const Math::Vec2 p = SurfacePoint(x, z);
    return (Sample(m_displacement, p.x, p.y) - Sample(m_previous, p.x, p.y)) * (1.0f / (m_time - m_previousTime));
}

}  // namespace Luma::Fluid
