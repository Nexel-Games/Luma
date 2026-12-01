#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Collision/CollisionFilter.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <variant>
#include <vector>
#include <memory>

namespace Luma::CRXSH::Collision {

enum class ShapeType : uint8_t {
    Sphere = 0,
    Box,
    Plane,
    Capsule,
    Compound
};

struct SphereShape {
    Real radius{0.5f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        return Math::AABB{Math::Vec3{-radius}, Math::Vec3{radius}};
    }
};

struct BoxShape {
    Math::Vec3 halfExtents{0.5f, 0.5f, 0.5f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        return Math::AABB{-halfExtents, halfExtents};
    }
};

struct PlaneShape {
    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
    Real distance{0.0f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        return Math::AABB{Math::Vec3{-10000.0f}, Math::Vec3{10000.0f}};
    }
};

struct CapsuleShape {
    Real radius{0.5f};
    Real halfHeight{0.5f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        const Real totalHalfY = halfHeight + radius;
        return Math::AABB{
            Math::Vec3{-radius, -totalHalfY, -radius},
            Math::Vec3{radius, totalHalfY, radius}
        };
    }
};

struct CompoundShape;

using ShapeData = std::variant<SphereShape, BoxShape, PlaneShape, CapsuleShape, std::shared_ptr<CompoundShape>>;

struct CompoundChild {
    ShapeData shape{SphereShape{0.5f}};
    Math::Transform localTransform{Math::Transform::identity()};
    Real massFraction{1.0f};
};

struct CompoundShape {
    std::vector<CompoundChild> children;

    [[nodiscard]] Math::AABB computeLocalAABB() const noexcept {
        Math::AABB combined;
        for (const auto& child : children) {
            Math::AABB childAABB;
            if (std::holds_alternative<SphereShape>(child.shape)) {
                childAABB = std::get<SphereShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<BoxShape>(child.shape)) {
                childAABB = std::get<BoxShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<PlaneShape>(child.shape)) {
                childAABB = std::get<PlaneShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<CapsuleShape>(child.shape)) {
                childAABB = std::get<CapsuleShape>(child.shape).computeLocalAABB();
            }
            combined.encapsulate(childAABB.transformed(child.localTransform));
        }
        return combined;
    }
};

struct ColliderDesc {
    ShapeData shape{SphereShape{0.5f}};
    Math::Transform localTransform{Math::Transform::identity()};
    CollisionFilter filter{};
    Real friction{0.5f};
    Real restitution{0.0f};

    [[nodiscard]] ShapeType getType() const noexcept {
        return static_cast<ShapeType>(shape.index());
    }

    [[nodiscard]] Math::AABB computeWorldAABB(const Math::Transform& worldTransform) const noexcept {
        const Math::Transform combined = worldTransform * localTransform;
        Math::AABB localAABB;
        if (std::holds_alternative<SphereShape>(shape)) {
            localAABB = std::get<SphereShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<BoxShape>(shape)) {
            localAABB = std::get<BoxShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<PlaneShape>(shape)) {
            localAABB = std::get<PlaneShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<CapsuleShape>(shape)) {
            localAABB = std::get<CapsuleShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<std::shared_ptr<CompoundShape>>(shape)) {
            const auto& comp = std::get<std::shared_ptr<CompoundShape>>(shape);
            if (comp) {
                localAABB = comp->computeLocalAABB();
            }
        }
        return localAABB.transformed(combined);
    }
};

} // namespace Luma::CRXSH::Collision
