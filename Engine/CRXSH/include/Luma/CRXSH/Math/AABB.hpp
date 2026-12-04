#pragma once

#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Mat3.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <algorithm>
#include <limits>

namespace Luma::CRXSH::Math {

struct AABB {
    Vec3 min{Vec3{std::numeric_limits<Real>::infinity()}};
    Vec3 max{Vec3{-std::numeric_limits<Real>::infinity()}};

    constexpr AABB() noexcept = default;
    constexpr AABB(const Vec3& inMin, const Vec3& inMax) noexcept : min(inMin), max(inMax) {}

    [[nodiscard]] static constexpr AABB fromCenterHalfExtents(const Vec3& center, const Vec3& halfExtents) noexcept {
        return {center - halfExtents, center + halfExtents};
    }

    [[nodiscard]] constexpr bool isValid() const noexcept {
        return min.x <= max.x && min.y <= max.y && min.z <= max.z;
    }

    [[nodiscard]] constexpr Vec3 center() const noexcept {
        return (min + max) * Real(0.5);
    }

    [[nodiscard]] constexpr Vec3 extents() const noexcept {
        return max - min;
    }

    [[nodiscard]] constexpr Vec3 halfExtents() const noexcept {
        return extents() * Real(0.5);
    }

    [[nodiscard]] constexpr bool contains(const Vec3& point) const noexcept {
        return point.x >= min.x && point.x <= max.x &&
               point.y >= min.y && point.y <= max.y &&
               point.z >= min.z && point.z <= max.z;
    }

    [[nodiscard]] constexpr bool intersects(const AABB& other) const noexcept {
        return min.x <= other.max.x && max.x >= other.min.x &&
               min.y <= other.max.y && max.y >= other.min.y &&
               min.z <= other.max.z && max.z >= other.min.z;
    }

    constexpr void encapsulate(const Vec3& point) noexcept {
        min = min.min(point);
        max = max.max(point);
    }

    constexpr void encapsulate(const AABB& other) noexcept {
        min = min.min(other.min);
        max = max.max(other.max);
    }

    [[nodiscard]] inline AABB transformed(const Transform& transform) const noexcept {
        if (!isValid()) {
            return *this;
        }
        const Vec3 c = center();
        const Vec3 h = halfExtents();

        const Mat3 rotMat = Mat3::fromQuaternion(transform.rotation);
        // Compute new half extents using absolute values of matrix entries
        const Vec3 newHalfExtents{
            std::abs(rotMat.rows[0].x) * h.x + std::abs(rotMat.rows[0].y) * h.y + std::abs(rotMat.rows[0].z) * h.z,
            std::abs(rotMat.rows[1].x) * h.x + std::abs(rotMat.rows[1].y) * h.y + std::abs(rotMat.rows[1].z) * h.z,
            std::abs(rotMat.rows[2].x) * h.x + std::abs(rotMat.rows[2].y) * h.y + std::abs(rotMat.rows[2].z) * h.z
        };

        const Vec3 newCenter = transform.transformPoint(c);
        return fromCenterHalfExtents(newCenter, newHalfExtents);
    }

    [[nodiscard]] inline bool isFinite() const noexcept {
        return min.isFinite() && max.isFinite();
    }
};

} // namespace Luma::CRXSH::Math
