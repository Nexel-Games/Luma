#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <algorithm>

namespace Luma::CRXSH::Math {

struct Vec2 {
    Real x{0.0f};
    Real y{0.0f};

    constexpr Vec2() noexcept = default;
    constexpr Vec2(Real inX, Real inY) noexcept : x(inX), y(inY) {}
    constexpr explicit Vec2(Real scalar) noexcept : x(scalar), y(scalar) {}

    [[nodiscard]] static constexpr Vec2 zero() noexcept { return {0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec2 one() noexcept { return {1.0f, 1.0f}; }
    [[nodiscard]] static constexpr Vec2 unitX() noexcept { return {1.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec2 unitY() noexcept { return {0.0f, 1.0f}; }

    [[nodiscard]] constexpr Vec2 operator+(const Vec2& rhs) const noexcept { return {x + rhs.x, y + rhs.y}; }
    [[nodiscard]] constexpr Vec2 operator-(const Vec2& rhs) const noexcept { return {x - rhs.x, y - rhs.y}; }
    [[nodiscard]] constexpr Vec2 operator-() const noexcept { return {-x, -y}; }
    [[nodiscard]] constexpr Vec2 operator*(Real scalar) const noexcept { return {x * scalar, y * scalar}; }
    [[nodiscard]] constexpr Vec2 operator/(Real scalar) const noexcept {
        const Real inv = Real(1.0) / scalar;
        return {x * inv, y * inv};
    }

    constexpr Vec2& operator+=(const Vec2& rhs) noexcept { x += rhs.x; y += rhs.y; return *this; }
    constexpr Vec2& operator-=(const Vec2& rhs) noexcept { x -= rhs.x; y -= rhs.y; return *this; }
    constexpr Vec2& operator*=(Real scalar) noexcept { x *= scalar; y *= scalar; return *this; }
    constexpr Vec2& operator/=(Real scalar) noexcept {
        const Real inv = Real(1.0) / scalar;
        x *= inv; y *= inv;
        return *this;
    }

    [[nodiscard]] constexpr Real dot(const Vec2& rhs) const noexcept { return x * rhs.x + y * rhs.y; }
    [[nodiscard]] constexpr Real lengthSquared() const noexcept { return x * x + y * y; }
    [[nodiscard]] inline Real length() const noexcept { return std::sqrt(lengthSquared()); }

    [[nodiscard]] inline Vec2 safeNormalize(const Vec2& fallback = zero(), Real eps = Epsilon) const noexcept {
        const Real lenSq = lengthSquared();
        if (lenSq <= eps * eps) {
            return fallback;
        }
        const Real invLen = Real(1.0) / std::sqrt(lenSq);
        return {x * invLen, y * invLen};
    }

    [[nodiscard]] inline bool isFinite() const noexcept {
        return Math::isFinite(x) && Math::isFinite(y);
    }
};

[[nodiscard]] constexpr Vec2 operator*(Real scalar, const Vec2& v) noexcept {
    return v * scalar;
}

} // namespace Luma::CRXSH::Math
