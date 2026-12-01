#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <algorithm>

namespace Luma::CRXSH::Math {

struct Vec3 {
    Real x{0.0f};
    Real y{0.0f};
    Real z{0.0f};

    constexpr Vec3() noexcept = default;
    constexpr Vec3(Real inX, Real inY, Real inZ) noexcept : x(inX), y(inY), z(inZ) {}
    constexpr explicit Vec3(Real scalar) noexcept : x(scalar), y(scalar), z(scalar) {}

    [[nodiscard]] static constexpr Vec3 zero() noexcept { return {0.0f, 0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 one() noexcept { return {1.0f, 1.0f, 1.0f}; }
    [[nodiscard]] static constexpr Vec3 unitX() noexcept { return {1.0f, 0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 unitY() noexcept { return {0.0f, 1.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 unitZ() noexcept { return {0.0f, 0.0f, 1.0f}; }
    [[nodiscard]] static constexpr Vec3 up() noexcept { return {0.0f, 1.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 down() noexcept { return {0.0f, -1.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 forward() noexcept { return {0.0f, 0.0f, -1.0f}; }
    [[nodiscard]] static constexpr Vec3 back() noexcept { return {0.0f, 0.0f, 1.0f}; }
    [[nodiscard]] static constexpr Vec3 right() noexcept { return {1.0f, 0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 left() noexcept { return {-1.0f, 0.0f, 0.0f}; }

    [[nodiscard]] constexpr Vec3 operator+(const Vec3& rhs) const noexcept { return {x + rhs.x, y + rhs.y, z + rhs.z}; }
    [[nodiscard]] constexpr Vec3 operator-(const Vec3& rhs) const noexcept { return {x - rhs.x, y - rhs.y, z - rhs.z}; }
    [[nodiscard]] constexpr Vec3 operator-() const noexcept { return {-x, -y, -z}; }
    [[nodiscard]] constexpr Vec3 operator*(Real scalar) const noexcept { return {x * scalar, y * scalar, z * scalar}; }
    [[nodiscard]] constexpr Vec3 operator*(const Vec3& rhs) const noexcept { return {x * rhs.x, y * rhs.y, z * rhs.z}; }
    [[nodiscard]] constexpr Vec3 operator/(Real scalar) const noexcept {
        const Real inv = Real(1.0) / scalar;
        return {x * inv, y * inv, z * inv};
    }

    constexpr Vec3& operator+=(const Vec3& rhs) noexcept { x += rhs.x; y += rhs.y; z += rhs.z; return *this; }
    constexpr Vec3& operator-=(const Vec3& rhs) noexcept { x -= rhs.x; y -= rhs.y; z -= rhs.z; return *this; }
    constexpr Vec3& operator*=(Real scalar) noexcept { x *= scalar; y *= scalar; z *= scalar; return *this; }
    constexpr Vec3& operator*=(const Vec3& rhs) noexcept { x *= rhs.x; y *= rhs.y; z *= rhs.z; return *this; }
    constexpr Vec3& operator/=(Real scalar) noexcept {
        const Real inv = Real(1.0) / scalar;
        x *= inv; y *= inv; z *= inv;
        return *this;
    }

    [[nodiscard]] constexpr Real dot(const Vec3& rhs) const noexcept {
        return x * rhs.x + y * rhs.y + z * rhs.z;
    }

    [[nodiscard]] constexpr Vec3 cross(const Vec3& rhs) const noexcept {
        return {
            y * rhs.z - z * rhs.y,
            z * rhs.x - x * rhs.z,
            x * rhs.y - y * rhs.x
        };
    }

    [[nodiscard]] constexpr Real lengthSquared() const noexcept {
        return x * x + y * y + z * z;
    }

    [[nodiscard]] inline Real length() const noexcept {
        return std::sqrt(lengthSquared());
    }

    [[nodiscard]] inline Vec3 safeNormalize(const Vec3& fallback = zero(), Real eps = Epsilon) const noexcept {
        const Real lenSq = lengthSquared();
        if (lenSq <= eps * eps) {
            return fallback;
        }
        const Real invLen = Real(1.0) / std::sqrt(lenSq);
        return {x * invLen, y * invLen, z * invLen};
    }

    [[nodiscard]] inline Vec3 normalized(const Vec3& fallback = zero()) const noexcept {
        return safeNormalize(fallback);
    }

    [[nodiscard]] inline bool isFinite() const noexcept {
        return Math::isFinite(x) && Math::isFinite(y) && Math::isFinite(z);
    }

    [[nodiscard]] inline bool isNearZero(Real eps = Epsilon) const noexcept {
        return lengthSquared() <= eps * eps;
    }

    [[nodiscard]] constexpr Vec3 min(const Vec3& rhs) const noexcept {
        return {(std::min)(x, rhs.x), (std::min)(y, rhs.y), (std::min)(z, rhs.z)};
    }

    [[nodiscard]] constexpr Vec3 max(const Vec3& rhs) const noexcept {
        return {(std::max)(x, rhs.x), (std::max)(y, rhs.y), (std::max)(z, rhs.z)};
    }
};

[[nodiscard]] constexpr Vec3 operator*(Real scalar, const Vec3& v) noexcept {
    return v * scalar;
}

} // namespace Luma::CRXSH::Math
