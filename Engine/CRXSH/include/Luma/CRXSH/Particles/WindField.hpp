#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <cstdint>
#include <cmath>

namespace Luma::CRXSH::Particles {

enum class WindMode {
    Uniform,
    Radial,
    Vortex,
    SeededGust
};

struct WindFieldDesc {
    WindMode mode{WindMode::Uniform};
    Math::Vec3 baseVelocity{0.0f, 0.0f, 0.0f}; // m/s
    Math::Vec3 origin{0.0f, 0.0f, 0.0f};
    Real radius{20.0f};                         // Falloff radius for radial/vortex
    Real vortexSpeed{5.0f};                     // Angular speed for vortex
    Real gustFrequency{1.0f};                   // Hz
    Real gustMagnitude{5.0f};                   // m/s
    uint32_t seed{1337};
};

class WindField {
public:
    explicit WindField(const WindFieldDesc& desc = {}) : m_desc(desc) {}

    void setDesc(const WindFieldDesc& desc) noexcept { m_desc = desc; }
    [[nodiscard]] const WindFieldDesc& getDesc() const noexcept { return m_desc; }

    [[nodiscard]] Math::Vec3 sample(const Math::Vec3& position, Real time) const noexcept;

    // Aerodynamic force on a surface element (triangle or particle)
    // F_aero = 0.5 * rho * Cd * A * |v_rel| * v_rel + lift
    [[nodiscard]] static Math::Vec3 computeAerodynamicForce(
        const Math::Vec3& objectVelocity,
        const Math::Vec3& windVelocity,
        const Math::Vec3& surfaceNormal,
        Real area,
        Real dragCoeff = 1.0f,
        Real liftCoeff = 0.5f,
        Real fluidDensity = 1.225f) noexcept;

private:
    WindFieldDesc m_desc;
};

} // namespace Luma::CRXSH::Particles
