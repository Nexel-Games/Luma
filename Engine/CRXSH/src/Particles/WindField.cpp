#include <Luma/CRXSH/Particles/WindField.hpp>
#include <algorithm>

namespace Luma::CRXSH::Particles {

Math::Vec3 WindField::sample(const Math::Vec3& position, Real time) const noexcept {
    switch (m_desc.mode) {
        case WindMode::Uniform:
            return m_desc.baseVelocity;

        case WindMode::Radial: {
            Math::Vec3 diff = position - m_desc.origin;
            Real dist = diff.length();
            if (dist < Math::Epsilon || dist > m_desc.radius) {
                return Math::Vec3::zero();
            }
            Real falloff = Real(1.0) - (dist / m_desc.radius);
            return (diff / dist) * (m_desc.baseVelocity.length() * falloff);
        }

        case WindMode::Vortex: {
            // Whirlwind swirling around Y axis at origin
            Math::Vec3 diff = position - m_desc.origin;
            Real r = std::sqrt(diff.x * diff.x + diff.z * diff.z);
            if (r < Math::Epsilon || r > m_desc.radius) {
                return m_desc.baseVelocity;
            }
            Real falloff = Real(1.0) - (r / m_desc.radius);
            // Tangent vector (-z, 0, x)
            Math::Vec3 tangent{-diff.z / r, 0.0f, diff.x / r};
            // Optional upward draft inside the vortex
            Math::Vec3 updraft{0.0f, m_desc.vortexSpeed * 0.3f * falloff, 0.0f};
            return m_desc.baseVelocity + (tangent * (m_desc.vortexSpeed * falloff)) + updraft;
        }

        case WindMode::SeededGust: {
            // Seeded deterministic gusting using multi-frequency sine wave harmonics
            const Real phase = time * m_desc.gustFrequency * Real(2.0 * Math::Pi);
            const Real seedOffset = static_cast<Real>(m_desc.seed % 1000) * 0.01f;

            // Spatial and temporal variation
            Real gustFactor = std::sin(phase + position.x * 0.2f + seedOffset) * 0.6f +
                              std::sin(phase * 2.3f + position.z * 0.3f) * 0.3f +
                              std::cos(phase * 0.7f + seedOffset * 1.5f) * 0.2f;

            // Modulate gust magnitude
            Real gust = std::max(Real(0.0), gustFactor) * m_desc.gustMagnitude;
            Math::Vec3 windDir = m_desc.baseVelocity.safeNormalize(Math::Vec3::unitX());
            return m_desc.baseVelocity + windDir * gust;
        }

        default:
            return m_desc.baseVelocity;
    }
}

Math::Vec3 WindField::computeAerodynamicForce(
    const Math::Vec3& objectVelocity,
    const Math::Vec3& windVelocity,
    const Math::Vec3& surfaceNormal,
    Real area,
    Real dragCoeff,
    Real liftCoeff,
    Real fluidDensity) noexcept
{
    const Math::Vec3 vRel = windVelocity - objectVelocity;
    const Real relSpeed = vRel.length();
    if (relSpeed < Math::Epsilon || area <= Math::Epsilon) {
        return Math::Vec3::zero();
    }

    const Math::Vec3 vRelDir = vRel / relSpeed;
    const Real normalDotV = surfaceNormal.dot(vRelDir);

    // Projected area facing relative airflow
    const Real effectiveArea = area * std::abs(normalDotV);
    const Real dynamicPressure = Real(0.5) * fluidDensity * relSpeed * relSpeed;

    // Drag force along relative wind direction
    const Math::Vec3 dragForce = vRelDir * (dynamicPressure * dragCoeff * effectiveArea);

    // Lift force perpendicular to airflow: n x (vRel x n)
    Math::Vec3 liftDir = (surfaceNormal - vRelDir * normalDotV).safeNormalize(Math::Vec3::zero());
    const Math::Vec3 liftForce = liftDir * (dynamicPressure * liftCoeff * effectiveArea * (Real(1.0) - std::abs(normalDotV)));

    return dragForce + liftForce;
}

} // namespace Luma::CRXSH::Particles
