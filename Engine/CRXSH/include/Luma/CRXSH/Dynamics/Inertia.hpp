#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Mat3.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>

namespace Luma::CRXSH::Dynamics {

class LUMA_API InertiaCalculator {
public:
    [[nodiscard]] static constexpr Math::Vec3 computeBoxInertia(const Math::Vec3& halfExtents, Real mass) noexcept {
        if (mass <= 0.0f) return Math::Vec3::zero();
        const Real factor = (1.0f / 3.0f) * mass;
        return {
            factor * (halfExtents.y * halfExtents.y + halfExtents.z * halfExtents.z),
            factor * (halfExtents.x * halfExtents.x + halfExtents.z * halfExtents.z),
            factor * (halfExtents.x * halfExtents.x + halfExtents.y * halfExtents.y)
        };
    }

    [[nodiscard]] static constexpr Math::Vec3 computeSphereInertia(Real radius, Real mass) noexcept {
        if (mass <= 0.0f) return Math::Vec3::zero();
        const Real i = (2.0f / 5.0f) * mass * radius * radius;
        return {i, i, i};
    }

    [[nodiscard]] static constexpr Math::Vec3 computeCapsuleInertia(Real radius, Real halfHeight, Real mass) noexcept {
        if (mass <= 0.0f) return Math::Vec3::zero();
        // Cylindrical body + hemispherical caps approximation
        const Real h = halfHeight * 2.0f;
        const Real r2 = radius * radius;
        const Real iY = 0.5f * mass * r2;
        const Real iXZ = (1.0f / 12.0f) * mass * (3.0f * r2 + h * h);
        return {iXZ, iY, iXZ};
    }

    [[nodiscard]] static Math::Vec3 computeInertiaFromCollider(const Collision::ColliderDesc& col, Real mass) noexcept {
        return std::visit([&](const auto& s) -> Math::Vec3 {
            using Type = std::decay_t<decltype(s)>;
            if constexpr (std::is_same_v<Type, Collision::SphereShape>) {
                return computeSphereInertia(s.radius, mass);
            } else if constexpr (std::is_same_v<Type, Collision::BoxShape>) {
                return computeBoxInertia(s.halfExtents, mass);
            } else if constexpr (std::is_same_v<Type, Collision::CapsuleShape>) {
                return computeCapsuleInertia(s.radius, s.halfHeight, mass);
            } else if constexpr (std::is_same_v<Type, std::shared_ptr<Collision::CompoundShape>>) {
                return Math::Vec3{mass, mass, mass};
            } else if constexpr (std::is_same_v<Type, Collision::ConvexShape>) {
                // Approximate the hull by the inertia of its local AABB.
                return computeBoxInertia(s.computeLocalAABB().halfExtents(), mass);
            } else if constexpr (std::is_same_v<Type, Collision::TriangleMeshShape>) {
                // Triangle meshes are static (mass <= 0 -> inertia unused); the
                // AABB approximation is a safe fallback if one is ever dynamic.
                return computeBoxInertia(s.computeLocalAABB().halfExtents(), mass);
            } else {
                return Math::Vec3::one();
            }
        }, col.shape);
    }

    [[nodiscard]] static Math::Mat3 computeWorldInvInertia(const Math::Vec3& localInvInertia, const Math::Quat& rotation) noexcept {
        const Math::Mat3 R = Math::Mat3::fromQuaternion(rotation);
        const Math::Mat3 invI_local = Math::Mat3::diagonal(localInvInertia);
        return R * invI_local * R.transposed();
    }
};

} // namespace Luma::CRXSH::Dynamics
