#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <cmath>
#include <numbers>

namespace Luma::CRXSH::Math {

constexpr Real Epsilon = Real(1e-6);
constexpr Real Pi = std::numbers::pi_v<Real>;
constexpr Real TwoPi = Real(2.0) * Pi;
constexpr Real HalfPi = Real(0.5) * Pi;
constexpr Real DegToRad = Pi / Real(180.0);
constexpr Real RadToDeg = Real(180.0) / Pi;

[[nodiscard]] constexpr Real radians(Real deg) noexcept {
    return deg * DegToRad;
}

[[nodiscard]] constexpr Real degrees(Real rad) noexcept {
    return rad * RadToDeg;
}

[[nodiscard]] inline bool isFinite(Real val) noexcept {
    return std::isfinite(val);
}

[[nodiscard]] inline bool isNearZero(Real val, Real eps = Epsilon) noexcept {
    return std::abs(val) <= eps;
}

[[nodiscard]] inline bool areEqual(Real a, Real b, Real eps = Epsilon) noexcept {
    return std::abs(a - b) <= eps;
}

} // namespace Luma::CRXSH::Math
