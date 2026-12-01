#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <cmath>

namespace Luma::CRXSH::Fluid {

class SPHKernels {
public:
    explicit SPHKernels(Real h = 0.2f) {
        setRadius(h);
    }

    void setRadius(Real h) noexcept {
        m_h = h;
        m_h2 = h * h;
        m_h3 = h * m_h2;
        m_h6 = m_h3 * m_h3;
        m_h9 = m_h6 * m_h3;

        // Poly6 factor: 315 / (64 * pi * h^9)
        m_poly6Factor = Real(315.0 / (64.0 * Math::Pi)) / m_h9;

        // Spiky gradient factor: -45 / (pi * h^6)
        m_spikyGradientFactor = Real(-45.0 / Math::Pi) / m_h6;

        // Viscosity laplacian factor: 45 / (pi * h^6)
        m_viscosityLaplacianFactor = Real(45.0 / Math::Pi) / m_h6;
    }

    [[nodiscard]] Real getRadius() const noexcept { return m_h; }
    [[nodiscard]] Real getRadiusSq() const noexcept { return m_h2; }

    // Poly6 kernel for density: W(r, h) = 315 / (64 * pi * h^9) * (h^2 - r^2)^3
    [[nodiscard]] Real poly6(Real rSq) const noexcept {
        if (rSq >= m_h2) return 0.0f;
        const Real term = m_h2 - rSq;
        return m_poly6Factor * term * term * term;
    }

    // Spiky gradient kernel: grad W(r, h) = -45 / (pi * h^6) * (h - r)^2 * (r / |r|)
    [[nodiscard]] Math::Vec3 spikyGradient(const Math::Vec3& rVec, Real rSq) const noexcept {
        if (rSq >= m_h2 || rSq <= Math::Epsilon) return Math::Vec3::zero();
        const Real r = std::sqrt(rSq);
        const Real diff = m_h - r;
        const Real factor = m_spikyGradientFactor * diff * diff * (Real(1.0) / r);
        return rVec * factor;
    }

    // Viscosity laplacian: laplace W(r, h) = 45 / (pi * h^6) * (h - r)
    [[nodiscard]] Real viscosityLaplacian(Real rSq) const noexcept {
        if (rSq >= m_h2) return 0.0f;
        const Real r = std::sqrt(rSq);
        return m_viscosityLaplacianFactor * (m_h - r);
    }

private:
    Real m_h{0.2f};
    Real m_h2{0.04f};
    Real m_h3{0.008f};
    Real m_h6{0.000064f};
    Real m_h9{0.000000512f};
    Real m_poly6Factor{0.0f};
    Real m_spikyGradientFactor{0.0f};
    Real m_viscosityLaplacianFactor{0.0f};
};

} // namespace Luma::CRXSH::Fluid
