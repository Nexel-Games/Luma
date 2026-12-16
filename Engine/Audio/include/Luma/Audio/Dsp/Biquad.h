#pragma once

#include <cmath>

#include "Luma/Core/Types.h"

// A single biquad (two-pole/two-zero) IIR filter: the building block of the
// parametric EQ, the multimode Filter effect, and the one-pole-ish tone/damping
// stages. Coefficients follow the Audio-EQ Cookbook (RBJ) formulas; processing
// uses Transposed Direct Form II for good numerical behaviour at audio rates.
//
// Header-only and dependency-free so the DSP unit tests can drive it directly.

namespace Luma::Audio::Dsp {

class Biquad {
public:
    // Reset the filter memory (call on a discontinuity / when (re)starting).
    void Reset() noexcept { m_z1 = 0.0; m_z2 = 0.0; }

    // Process one sample.
    inline f32 Process(f32 x) noexcept {
        const f64 in = static_cast<f64>(x);
        const f64 y = m_b0 * in + m_z1;
        m_z1 = m_b1 * in - m_a1 * y + m_z2;
        m_z2 = m_b2 * in - m_a2 * y;
        return static_cast<f32>(y);
    }

    // Set normalized coefficients directly (a0 already divided out).
    void SetCoeffs(f64 b0, f64 b1, f64 b2, f64 a1, f64 a2) noexcept {
        m_b0 = b0; m_b1 = b1; m_b2 = b2; m_a1 = a1; m_a2 = a2;
    }

    // Pass-through (identity) filter.
    void SetBypass() noexcept { SetCoeffs(1.0, 0.0, 0.0, 0.0, 0.0); }

    // --- Cookbook designs. `sr` is the sample rate, `f` the corner frequency. ---

    void SetLowPass(f64 sr, f64 f, f64 q) noexcept {
        f64 w0, cs, sn, alpha; Omega(sr, f, q, w0, cs, sn, alpha);
        const f64 b1 = 1.0 - cs;
        const f64 b0 = b1 * 0.5;
        Normalize(b0, b1, b0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
    }
    void SetHighPass(f64 sr, f64 f, f64 q) noexcept {
        f64 w0, cs, sn, alpha; Omega(sr, f, q, w0, cs, sn, alpha);
        const f64 b1 = -(1.0 + cs);
        const f64 b0 = (1.0 + cs) * 0.5;
        Normalize(b0, b1, b0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
    }
    void SetBandPass(f64 sr, f64 f, f64 q) noexcept {  // constant 0 dB peak gain
        f64 w0, cs, sn, alpha; Omega(sr, f, q, w0, cs, sn, alpha);
        Normalize(alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
    }
    void SetNotch(f64 sr, f64 f, f64 q) noexcept {
        f64 w0, cs, sn, alpha; Omega(sr, f, q, w0, cs, sn, alpha);
        Normalize(1.0, -2.0 * cs, 1.0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
    }
    void SetPeaking(f64 sr, f64 f, f64 q, f64 gainDb) noexcept {
        f64 w0, cs, sn, alpha; Omega(sr, f, q, w0, cs, sn, alpha);
        const f64 A = std::pow(10.0, gainDb / 40.0);
        Normalize(1.0 + alpha * A, -2.0 * cs, 1.0 - alpha * A,
                  1.0 + alpha / A, -2.0 * cs, 1.0 - alpha / A);
    }
    void SetLowShelf(f64 sr, f64 f, f64 gainDb) noexcept {
        const f64 A = std::pow(10.0, gainDb / 40.0);
        f64 w0, cs, sn, alpha; Omega(sr, f, 0.707, w0, cs, sn, alpha);
        const f64 tsa = 2.0 * std::sqrt(A) * alpha;
        const f64 ap1 = A + 1.0, am1 = A - 1.0;
        Normalize(A * (ap1 - am1 * cs + tsa), 2.0 * A * (am1 - ap1 * cs),
                  A * (ap1 - am1 * cs - tsa), ap1 + am1 * cs + tsa,
                  -2.0 * (am1 + ap1 * cs), ap1 + am1 * cs - tsa);
    }
    void SetHighShelf(f64 sr, f64 f, f64 gainDb) noexcept {
        const f64 A = std::pow(10.0, gainDb / 40.0);
        f64 w0, cs, sn, alpha; Omega(sr, f, 0.707, w0, cs, sn, alpha);
        const f64 tsa = 2.0 * std::sqrt(A) * alpha;
        const f64 ap1 = A + 1.0, am1 = A - 1.0;
        Normalize(A * (ap1 + am1 * cs + tsa), -2.0 * A * (am1 + ap1 * cs),
                  A * (ap1 + am1 * cs - tsa), ap1 - am1 * cs + tsa,
                  2.0 * (am1 - ap1 * cs), ap1 - am1 * cs - tsa);
    }

private:
    static void Omega(f64 sr, f64 f, f64 q, f64& w0, f64& cs, f64& sn, f64& alpha) noexcept {
        if (sr < 1.0) sr = 48000.0;
        if (f < 1.0) f = 1.0;
        if (f > sr * 0.49) f = sr * 0.49;      // keep below Nyquist
        if (q < 0.05) q = 0.05;
        w0 = 2.0 * 3.14159265358979323846 * f / sr;
        cs = std::cos(w0);
        sn = std::sin(w0);
        alpha = sn / (2.0 * q);
    }
    void Normalize(f64 b0, f64 b1, f64 b2, f64 a0, f64 a1, f64 a2) noexcept {
        if (std::abs(a0) < 1e-20) a0 = 1.0;
        const f64 inv = 1.0 / a0;
        m_b0 = b0 * inv; m_b1 = b1 * inv; m_b2 = b2 * inv;
        m_a1 = a1 * inv; m_a2 = a2 * inv;
    }

    f64 m_b0 = 1.0, m_b1 = 0.0, m_b2 = 0.0, m_a1 = 0.0, m_a2 = 0.0;
    f64 m_z1 = 0.0, m_z2 = 0.0;
};

}  // namespace Luma::Audio::Dsp
