#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>
#include <array>

namespace Luma::CRXSH::Math {

struct Mat3 {
    // Row-major storage: rows[0] is row 0, etc.
    std::array<Vec3, 3> rows{Vec3::unitX(), Vec3::unitY(), Vec3::unitZ()};

    constexpr Mat3() noexcept = default;
    constexpr Mat3(const Vec3& row0, const Vec3& row1, const Vec3& row2) noexcept
        : rows{row0, row1, row2} {}

    [[nodiscard]] static constexpr Mat3 identity() noexcept {
        return {
            Vec3{1.0f, 0.0f, 0.0f},
            Vec3{0.0f, 1.0f, 0.0f},
            Vec3{0.0f, 0.0f, 1.0f}
        };
    }

    [[nodiscard]] static constexpr Mat3 zero() noexcept {
        return {Vec3::zero(), Vec3::zero(), Vec3::zero()};
    }

    [[nodiscard]] static constexpr Mat3 diagonal(Real d0, Real d1, Real d2) noexcept {
        return {
            Vec3{d0, 0.0f, 0.0f},
            Vec3{0.0f, d1, 0.0f},
            Vec3{0.0f, 0.0f, d2}
        };
    }

    [[nodiscard]] static constexpr Mat3 diagonal(const Vec3& d) noexcept {
        return diagonal(d.x, d.y, d.z);
    }

    [[nodiscard]] static inline Mat3 fromQuaternion(const Quat& q) noexcept {
        const Real x2 = q.x + q.x;
        const Real y2 = q.y + q.y;
        const Real z2 = q.z + q.z;
        const Real xx = q.x * x2;
        const Real xy = q.x * y2;
        const Real xz = q.x * z2;
        const Real yy = q.y * y2;
        const Real yz = q.y * z2;
        const Real zz = q.z * z2;
        const Real wx = q.w * x2;
        const Real wy = q.w * y2;
        const Real wz = q.w * z2;

        return {
            Vec3{Real(1.0) - (yy + zz), xy - wz, xz + wy},
            Vec3{xy + wz, Real(1.0) - (xx + zz), yz - wx},
            Vec3{xz - wy, yz + wx, Real(1.0) - (xx + yy)}
        };
    }

    [[nodiscard]] constexpr Vec3 operator*(const Vec3& v) const noexcept {
        return {
            rows[0].dot(v),
            rows[1].dot(v),
            rows[2].dot(v)
        };
    }

    [[nodiscard]] constexpr Mat3 operator*(const Mat3& rhs) const noexcept {
        const Mat3 rhsT = rhs.transposed();
        return {
            Vec3{rows[0].dot(rhsT.rows[0]), rows[0].dot(rhsT.rows[1]), rows[0].dot(rhsT.rows[2])},
            Vec3{rows[1].dot(rhsT.rows[0]), rows[1].dot(rhsT.rows[1]), rows[1].dot(rhsT.rows[2])},
            Vec3{rows[2].dot(rhsT.rows[0]), rows[2].dot(rhsT.rows[1]), rows[2].dot(rhsT.rows[2])}
        };
    }

    [[nodiscard]] constexpr Mat3 operator+(const Mat3& rhs) const noexcept {
        return {rows[0] + rhs.rows[0], rows[1] + rhs.rows[1], rows[2] + rhs.rows[2]};
    }

    [[nodiscard]] constexpr Mat3 operator-(const Mat3& rhs) const noexcept {
        return {rows[0] - rhs.rows[0], rows[1] - rhs.rows[1], rows[2] - rhs.rows[2]};
    }

    [[nodiscard]] constexpr Mat3 operator*(Real scalar) const noexcept {
        return {rows[0] * scalar, rows[1] * scalar, rows[2] * scalar};
    }

    [[nodiscard]] constexpr Mat3 transposed() const noexcept {
        return {
            Vec3{rows[0].x, rows[1].x, rows[2].x},
            Vec3{rows[0].y, rows[1].y, rows[2].y},
            Vec3{rows[0].z, rows[1].z, rows[2].z}
        };
    }

    [[nodiscard]] constexpr Real determinant() const noexcept {
        return rows[0].x * (rows[1].y * rows[2].z - rows[1].z * rows[2].y)
             - rows[0].y * (rows[1].x * rows[2].z - rows[1].z * rows[2].x)
             + rows[0].z * (rows[1].x * rows[2].y - rows[1].y * rows[2].x);
    }

    [[nodiscard]] inline Mat3 safeInvert(const Mat3& fallback = identity(), Real eps = Epsilon) const noexcept {
        const Real det = determinant();
        if (std::abs(det) <= eps) {
            return fallback;
        }
        const Real invDet = Real(1.0) / det;
        return {
            Vec3{
                (rows[1].y * rows[2].z - rows[1].z * rows[2].y) * invDet,
                (rows[0].z * rows[2].y - rows[0].y * rows[2].z) * invDet,
                (rows[0].y * rows[1].z - rows[0].z * rows[1].y) * invDet
            },
            Vec3{
                (rows[1].z * rows[2].x - rows[1].x * rows[2].z) * invDet,
                (rows[0].x * rows[2].z - rows[0].z * rows[2].x) * invDet,
                (rows[0].z * rows[1].x - rows[0].x * rows[1].z) * invDet
            },
            Vec3{
                (rows[1].x * rows[2].y - rows[1].y * rows[2].x) * invDet,
                (rows[0].y * rows[2].x - rows[0].x * rows[2].y) * invDet,
                (rows[0].x * rows[1].y - rows[0].y * rows[1].x) * invDet
            }
        };
    }

    [[nodiscard]] inline bool isFinite() const noexcept {
        return rows[0].isFinite() && rows[1].isFinite() && rows[2].isFinite();
    }
};

} // namespace Luma::CRXSH::Math
