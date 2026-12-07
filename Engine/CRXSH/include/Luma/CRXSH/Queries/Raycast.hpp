#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>

namespace Luma::CRXSH::Queries {

struct Ray {
    Math::Vec3 origin{Math::Vec3::zero()};
    Math::Vec3 direction{Math::Vec3::forward()}; // Assumed normalized
    Real maxDistance{1000.0f};

    [[nodiscard]] constexpr Math::Vec3 pointAt(Real t) const noexcept {
        return origin + direction * t;
    }
};

struct RaycastHit {
    BodyHandle bodyHandle{};
    Math::Vec3 position{Math::Vec3::zero()};
    Math::Vec3 normal{Math::Vec3::up()};
    Real distance{0.0f};
    bool hasHit{false};
};

class LUMA_API Raycaster {
public:
    static bool intersectAABB(
        const Ray& ray, const Math::AABB& aabb, Real& outDistance);

    static bool intersectSphere(
        const Ray& ray, const Collision::SphereShape& sphere,
        const Math::Transform& transform, RaycastHit& outHit);

    static bool intersectPlane(
        const Ray& ray, const Collision::PlaneShape& plane,
        const Math::Transform& transform, RaycastHit& outHit);

    static bool intersectBox(
        const Ray& ray, const Collision::BoxShape& box,
        const Math::Transform& transform, RaycastHit& outHit);

    // Terrain: marches the ray through the heightfield's box and refines the
    // first crossing of the surface. A ray starting under it hits at 0.
    static bool intersectHeightfield(
        const Ray& ray, const Collision::HeightfieldShape& heightfield,
        const Math::Transform& transform, RaycastHit& outHit);

    static bool intersectCollider(
        const Ray& ray, const Collision::ColliderDesc& collider,
        const Math::Transform& transform, RaycastHit& outHit);
};

} // namespace Luma::CRXSH::Queries
