#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>

namespace Luma::CRXSH::Math {

struct Mat3;

struct Quat {
    Real x{0.0f};
    Real y{0.0f};
    Real z{0.0f};
    Real w{1.0f};

    constexpr Quat() noexcept = default;
    constexpr Quat(Real inX, Real inY, Real inZ, Real inW) noexcept : x(inX), y(inY), z(inZ), w(inW) {}
    constexpr Quat(const Vec3& v, Real inW) noexcept : x(v.x), y(v.y), z(v.z), w(inW) {}

    [[nodiscard]] static constexpr Quat identity() noexcept { return {0.0f, 0.0f, 0.0f, 1.0f}; }

    [[nodiscard]] static inline Quat fromAxisAngle(const Vec3& axis, Real angleRadians) noexcept {
        const Vec3 normAxis = axis.safeNormalize(Vec3::up());
        const Real halfAngle = angleRadians * Real(0.5);
        const Real s = std::sin(halfAngle);
        return {normAxis.x * s, normAxis.y * s, normAxis.z * s, std::cos(halfAngle)};
    }

    [[nodiscard]] constexpr Quat operator+(const Quat& rhs) const noexcept {
        return {x + rhs.x, y + rhs.y, z + rhs.z, w + rhs.w};
    }

    [[nodiscard]] constexpr Quat operator-(const Quat& rhs) const noexcept {
        return {x - rhs.x, y - rhs.y, z - rhs.z, w - rhs.w};
    }

    [[nodiscard]] constexpr Quat operator-() const noexcept {
        return {-x, -y, -z, -w};
    }

    [[nodiscard]] constexpr Quat operator*(Real scalar) const noexcept {
        return {x * scalar, y * scalar, z * scalar, w * scalar};
    }

    [[nodiscard]] constexpr Quat operator*(const Quat& rhs) const noexcept {
        return {
            w * rhs.x + x * rhs.w + y * rhs.z - z * rhs.y,
            w * rhs.y - x * rhs.z + y * rhs.w + z * rhs.x,
            w * rhs.z + x * rhs.y - y * rhs.x + z * rhs.w,
            w * rhs.w - x * rhs.x - y * rhs.y - z * rhs.z
        };
    }

    constexpr Quat& operator*=(const Quat& rhs) noexcept {
        *this = *this * rhs;
        return *this;
    }

    [[nodiscard]] constexpr Real dot(const Quat& rhs) const noexcept {
        return x * rhs.x + y * rhs.y + z * rhs.z + w * rhs.w;
    }

    [[nodiscard]] constexpr Real lengthSquared() const noexcept {
        return x * x + y * y + z * z + w * w;
    }

    [[nodiscard]] inline Real length() const noexcept {
        return std::sqrt(lengthSquared());
    }

    [[nodiscard]] constexpr Quat conjugate() const noexcept {
        return {-x, -y, -z, w};
    }

    [[nodiscard]] inline Quat safeNormalize(const Quat& fallback = identity(), Real eps = Epsilon) const noexcept {
        const Real lenSq = lengthSquared();
        if (lenSq <= eps * eps) {
            return fallback;
        }
        const Real invLen = Real(1.0) / std::sqrt(lenSq);
        return {x * invLen, y * invLen, z * invLen, w * invLen};
    }

    [[nodiscard]] constexpr Vec3 rotate(const Vec3& v) const noexcept {
        // v' = v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v)
        const Vec3 qv{x, y, z};
        const Vec3 t = Real(2.0) * qv.cross(v);
        return v + (w * t) + qv.cross(t);
    }

    [[nodiscard]] inline bool isFinite() const noexcept {
        return Math::isFinite(x) && Math::isFinite(y) && Math::isFinite(z) && Math::isFinite(w);
    }
};

[[nodiscard]] constexpr Quat operator*(Real scalar, const Quat& q) noexcept {
    return q * scalar;
}

} // namespace Luma::CRXSH::Math
