#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>

namespace Luma::CRXSH::Math {

struct Vec4 {
    Real x{0.0f};
    Real y{0.0f};
    Real z{0.0f};
    Real w{0.0f};

    constexpr Vec4() noexcept = default;
    constexpr Vec4(Real inX, Real inY, Real inZ, Real inW) noexcept : x(inX), y(inY), z(inZ), w(inW) {}
    constexpr Vec4(const Vec3& xyz, Real inW) noexcept : x(xyz.x), y(xyz.y), z(xyz.z), w(inW) {}
    constexpr explicit Vec4(Real scalar) noexcept : x(scalar), y(scalar), z(scalar), w(scalar) {}

    [[nodiscard]] static constexpr Vec4 zero() noexcept { return {0.0f, 0.0f, 0.0f, 0.0f}; }

    [[nodiscard]] constexpr Vec4 operator+(const Vec4& rhs) const noexcept { return {x + rhs.x, y + rhs.y, z + rhs.z, w + rhs.w}; }
    [[nodiscard]] constexpr Vec4 operator-(const Vec4& rhs) const noexcept { return {x - rhs.x, y - rhs.y, z - rhs.z, w - rhs.w}; }
    [[nodiscard]] constexpr Vec4 operator-() const noexcept { return {-x, -y, -z, -w}; }
    [[nodiscard]] constexpr Vec4 operator*(Real scalar) const noexcept { return {x * scalar, y * scalar, z * scalar, w * scalar}; }
    [[nodiscard]] constexpr Vec4 operator/(Real scalar) const noexcept {
        const Real inv = Real(1.0) / scalar;
        return {x * inv, y * inv, z * inv, w * inv};
    }

    [[nodiscard]] constexpr Real dot(const Vec4& rhs) const noexcept {
        return x * rhs.x + y * rhs.y + z * rhs.z + w * rhs.w;
    }

    [[nodiscard]] constexpr Real lengthSquared() const noexcept {
        return x * x + y * y + z * z + w * w;
    }

    [[nodiscard]] inline Real length() const noexcept {
        return std::sqrt(lengthSquared());
    }

    [[nodiscard]] inline bool isFinite() const noexcept {
        return Math::isFinite(x) && Math::isFinite(y) && Math::isFinite(z) && Math::isFinite(w);
    }
};

[[nodiscard]] constexpr Vec4 operator*(Real scalar, const Vec4& v) noexcept {
    return v * scalar;
}

} // namespace Luma::CRXSH::Math
