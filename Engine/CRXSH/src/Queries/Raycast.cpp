#include <Luma/CRXSH/Queries/Raycast.hpp>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH::Queries {

bool Raycaster::intersectAABB(const Ray& ray, const Math::AABB& aabb, Real& outDistance) {
    Real tMin = 0.0f;
    Real tMax = ray.maxDistance;

    const Math::Vec3 invDir{
        (std::abs(ray.direction.x) > Math::Epsilon) ? (1.0f / ray.direction.x) : 1e9f,
        (std::abs(ray.direction.y) > Math::Epsilon) ? (1.0f / ray.direction.y) : 1e9f,
        (std::abs(ray.direction.z) > Math::Epsilon) ? (1.0f / ray.direction.z) : 1e9f
    };

    for (int i = 0; i < 3; ++i) {
        const Real origin = (i == 0) ? ray.origin.x : ((i == 1) ? ray.origin.y : ray.origin.z);
        const Real inv = (i == 0) ? invDir.x : ((i == 1) ? invDir.y : invDir.z);
        const Real bMin = (i == 0) ? aabb.min.x : ((i == 1) ? aabb.min.y : aabb.min.z);
        const Real bMax = (i == 0) ? aabb.max.x : ((i == 1) ? aabb.max.y : aabb.max.z);

        Real t1 = (bMin - origin) * inv;
        Real t2 = (bMax - origin) * inv;

        if (t1 > t2) {
            std::swap(t1, t2);
        }

        tMin = (std::max)(tMin, t1);
        tMax = (std::min)(tMax, t2);

        if (tMin > tMax) {
            return false;
        }
    }

    outDistance = tMin;
    return true;
}

bool Raycaster::intersectSphere(
    const Ray& ray, const Collision::SphereShape& sphere,
    const Math::Transform& transform, RaycastHit& outHit) {
    const Math::Vec3 m = ray.origin - transform.position;
    const Real b = m.dot(ray.direction);
    const Real c = m.dot(m) - sphere.radius * sphere.radius;

    if (c > 0.0f && b > 0.0f) {
        return false;
    }

    const Real discr = b * b - c;
    if (discr < 0.0f) {
        return false;
    }

    Real t = -b - std::sqrt(discr);
    if (t < 0.0f) {
        t = -b + std::sqrt(discr);
    }

    if (t < 0.0f || t > ray.maxDistance) {
        return false;
    }

    outHit.distance = t;
    outHit.position = ray.pointAt(t);
    outHit.normal = (outHit.position - transform.position).safeNormalize(Math::Vec3::up());
    outHit.hasHit = true;
    return true;
}

bool Raycaster::intersectPlane(
    const Ray& ray, const Collision::PlaneShape& plane,
    const Math::Transform& transform, RaycastHit& outHit) {
    const Math::Vec3 worldNormal = transform.rotation.rotate(plane.normal).safeNormalize(Math::Vec3::up());
    const Math::Vec3 planeOrigin = transform.transformPoint(plane.normal * plane.distance);

    const Real denom = worldNormal.dot(ray.direction);
    if (std::abs(denom) < 1e-6f) {
        return false; // Parallel to plane
    }

    const Real t = (planeOrigin - ray.origin).dot(worldNormal) / denom;
    if (t < 0.0f || t > ray.maxDistance) {
        return false;
    }

    outHit.distance = t;
    outHit.position = ray.pointAt(t);
    outHit.normal = (denom < 0.0f) ? worldNormal : -worldNormal;
    outHit.hasHit = true;
    return true;
}

bool Raycaster::intersectBox(
    const Ray& ray, const Collision::BoxShape& box,
    const Math::Transform& transform, RaycastHit& outHit) {
    // Transform ray into box local coordinates
    const Math::Vec3 localOrigin = transform.inverseTransformPoint(ray.origin);
    const Math::Vec3 localDir = transform.inverseTransformVector(ray.direction);

    Ray localRay{localOrigin, localDir.safeNormalize(), ray.maxDistance};
    const Math::AABB localAABB{-box.halfExtents, box.halfExtents};

    Real tMin = 0.0f;
    Real tMax = ray.maxDistance;
    int hitAxis = -1;
    Real hitSign = 0.0f;

    for (int i = 0; i < 3; ++i) {
        const Real origin = (i == 0) ? localRay.origin.x : ((i == 1) ? localRay.origin.y : localRay.origin.z);
        const Real dir = (i == 0) ? localRay.direction.x : ((i == 1) ? localRay.direction.y : localRay.direction.z);
        const Real h = (i == 0) ? box.halfExtents.x : ((i == 1) ? box.halfExtents.y : box.halfExtents.z);

        if (std::abs(dir) < 1e-6f) {
            if (origin < -h || origin > h) return false;
            continue;
        }

        Real inv = 1.0f / dir;
        Real t1 = (-h - origin) * inv;
        Real t2 = (h - origin) * inv;
        Real sign = -1.0f;

        if (t1 > t2) {
            std::swap(t1, t2);
            sign = 1.0f;
        }

        if (t1 > tMin) {
            tMin = t1;
            hitAxis = i;
            hitSign = sign;
        }
        tMax = (std::min)(tMax, t2);

        if (tMin > tMax) {
            return false;
        }
    }

    if (tMin < 0.0f || tMin > ray.maxDistance) {
        return false;
    }

    Math::Vec3 localNormal = Math::Vec3::up();
    if (hitAxis == 0) localNormal = Math::Vec3{hitSign, 0.0f, 0.0f};
    else if (hitAxis == 1) localNormal = Math::Vec3{0.0f, hitSign, 0.0f};
    else if (hitAxis == 2) localNormal = Math::Vec3{0.0f, 0.0f, hitSign};

    outHit.distance = tMin;
    outHit.position = ray.pointAt(tMin);
    outHit.normal = transform.transformVector(localNormal).safeNormalize(Math::Vec3::up());
    outHit.hasHit = true;
    return true;
}

bool Raycaster::intersectHeightfield(
    const Ray& ray, const Collision::HeightfieldShape& heightfield,
    const Math::Transform& transform, RaycastHit& outHit) {
    if (!heightfield.data || !heightfield.data->valid()) return false;
    const Collision::HeightfieldData& d = *heightfield.data;
    // Local ray (the transform is rigid: distances are unchanged).
    Ray local;
    local.origin = transform.inverseTransformPoint(ray.origin);
    local.direction = transform.inverseTransformVector(ray.direction);
    local.maxDistance = ray.maxDistance;
    const Math::AABB box = heightfield.computeLocalAABB();
    Real tEnter = 0.0f;
    if (!intersectAABB(local, box, tEnter)) return false;
    // Exit distance: clip against the box from the far side.
    Ray reverse;
    reverse.origin = local.pointAt(ray.maxDistance);
    reverse.direction = -local.direction;
    reverse.maxDistance = ray.maxDistance;
    Real fromEnd = 0.0f;
    const Real tExit = intersectAABB(reverse, box, fromEnd) ? ray.maxDistance - fromEnd : ray.maxDistance;

    auto above = [&](Real t, Real& gap, Math::Vec3& n) {
        const Math::Vec3 p = local.pointAt(t);
        Real h = 0.0f;
        if (!d.sample(p.x, p.z, h, n)) return false;
        gap = p.y - h;
        return true;
    };
    auto report = [&](Real t, const Math::Vec3& n) {
        outHit.distance = t;
        outHit.position = ray.pointAt(t);
        outHit.normal = transform.transformVector(n).safeNormalize(Math::Vec3::up());
        outHit.hasHit = true;
        return true;
    };
    const Real step = std::max(Real(0.5f) * std::min(d.spacingX, d.spacingZ), Real(1e-3f));
    Real prevT = tEnter;
    Real gap = 0.0f;
    Math::Vec3 n;
    bool prevValid = above(tEnter, gap, n);
    if (prevValid && gap <= 0.0f) return report(tEnter, n);
    for (Real t = tEnter + step; t <= tExit + step; t += step) {
        const Real tc = std::min(t, tExit);
        Real g = 0.0f;
        const bool valid = above(tc, g, n);
        if (valid && g <= 0.0f) {
            if (!prevValid) return report(tc, n);
            Real lo = prevT, hi = tc;
            for (int i = 0; i < 20; ++i) {
                const Real mid = 0.5f * (lo + hi);
                Real gm = 0.0f;
                Math::Vec3 nm;
                if (above(mid, gm, nm) && gm <= 0.0f) hi = mid;
                else lo = mid;
            }
            above(hi, g, n);
            return report(hi, n);
        }
        prevT = tc;
        prevValid = valid;
        if (tc >= tExit) break;
    }
    return false;
}

bool Raycaster::intersectCollider(
    const Ray& ray, const Collision::ColliderDesc& collider,
    const Math::Transform& transform, RaycastHit& outHit) {
    const Math::Transform combined = transform * collider.localTransform;

    return std::visit([&](const auto& shape) -> bool {
        using ShapeType = std::decay_t<decltype(shape)>;
        if constexpr (std::is_same_v<ShapeType, Collision::SphereShape>) {
            return intersectSphere(ray, shape, combined, outHit);
        } else if constexpr (std::is_same_v<ShapeType, Collision::BoxShape>) {
            return intersectBox(ray, shape, combined, outHit);
        } else if constexpr (std::is_same_v<ShapeType, Collision::PlaneShape>) {
            return intersectPlane(ray, shape, combined, outHit);
        } else if constexpr (std::is_same_v<ShapeType, Collision::CapsuleShape>) {
            // Approximate capsule raycast with cylinder core + endpoints
            Collision::SphereShape s{shape.radius};
            return intersectSphere(ray, s, combined, outHit);
        } else if constexpr (std::is_same_v<ShapeType, Collision::HeightfieldShape>) {
            return intersectHeightfield(ray, shape, combined, outHit);
        } else if constexpr (std::is_same_v<ShapeType, Collision::ConvexShape>) {
            // Approximate the hull by its (possibly off-centre) local AABB.
            const Math::AABB bb = shape.computeLocalAABB();
            Collision::BoxShape box{bb.halfExtents()};
            Math::Transform shifted = combined;
            shifted.position = combined.transformPoint(bb.center());
            return intersectBox(ray, box, shifted, outHit);
        } else if constexpr (std::is_same_v<ShapeType, Collision::TriangleMeshShape>) {
            // Exact per-triangle intersection through the mesh BVH.
            if (!shape.data || !shape.data->valid()) return false;
            const Math::Vec3 localOrigin = combined.inverseTransformPoint(ray.origin);
            const Math::Vec3 localDir = combined.inverseTransformVector(ray.direction);
            Real t = 0.0f;
            Math::Vec3 localNormal;
            if (!shape.data->raycastLocal(localOrigin, localDir, ray.maxDistance, t, localNormal)) {
                return false;
            }
            outHit.hasHit = true;
            outHit.distance = t;
            outHit.position = ray.pointAt(t);
            outHit.normal = combined.transformVector(localNormal).safeNormalize(Math::Vec3::up());
            return true;
        } else if constexpr (std::is_same_v<ShapeType, std::shared_ptr<Collision::CompoundShape>>) {
            if (!shape) return false;
            bool hitAny = false;
            Real closestDist = ray.maxDistance;
            for (const auto& child : shape->children) {
                Collision::ColliderDesc childCol;
                childCol.shape = child.shape;
                childCol.localTransform = child.localTransform;
                RaycastHit childHit;
                if (intersectCollider(ray, childCol, combined, childHit)) {
                    if (childHit.distance < closestDist) {
                        closestDist = childHit.distance;
                        outHit = childHit;
                        hitAny = true;
                    }
                }
            }
            return hitAny;
        } else {
            return false;
        }
    }, collider.shape);
}

} // namespace Luma::CRXSH::Queries
