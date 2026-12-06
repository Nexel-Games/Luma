#pragma once

#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>

namespace Luma::CRXSH::Math {

struct Transform {
    Vec3 position{Vec3::zero()};
    Quat rotation{Quat::identity()};

    constexpr Transform() noexcept = default;
    constexpr Transform(const Vec3& pos, const Quat& rot) noexcept : position(pos), rotation(rot) {}
    constexpr explicit Transform(const Vec3& pos) noexcept : position(pos), rotation(Quat::identity()) {}

    [[nodiscard]] static constexpr Transform identity() noexcept {
        return {Vec3::zero(), Quat::identity()};
    }

    [[nodiscard]] constexpr Vec3 transformPoint(const Vec3& point) const noexcept {
        return rotation.rotate(point) + position;
    }

    [[nodiscard]] constexpr Vec3 transformVector(const Vec3& vector) const noexcept {
        return rotation.rotate(vector);
    }

    [[nodiscard]] constexpr Vec3 inverseTransformPoint(const Vec3& point) const noexcept {
        return rotation.conjugate().rotate(point - position);
    }

    [[nodiscard]] constexpr Vec3 inverseTransformVector(const Vec3& vector) const noexcept {
        return rotation.conjugate().rotate(vector);
    }

    [[nodiscard]] constexpr Transform inverse() const noexcept {
        const Quat invRot = rotation.conjugate();
        return {invRot.rotate(-position), invRot};
    }

    [[nodiscard]] constexpr Transform operator*(const Transform& rhs) const noexcept {
        return {
            transformPoint(rhs.position),
            (rotation * rhs.rotation).safeNormalize()
        };
    }

    [[nodiscard]] inline bool isFinite() const noexcept {
        return position.isFinite() && rotation.isFinite();
    }
};

} // namespace Luma::CRXSH::Math
