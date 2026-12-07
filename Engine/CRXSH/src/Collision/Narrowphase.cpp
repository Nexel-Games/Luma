#include <Luma/CRXSH/Collision/Narrowphase.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

namespace Luma::CRXSH::Collision {

namespace {

void closestPointsSegments(
    const Math::Vec3& p1, const Math::Vec3& q1,
    const Math::Vec3& p2, const Math::Vec3& q2,
    Math::Vec3& c1, Math::Vec3& c2) {
    const Math::Vec3 d1 = q1 - p1;
    const Math::Vec3 d2 = q2 - p2;
    const Math::Vec3 r = p1 - p2;
    const Real a = d1.dot(d1);
    const Real e = d2.dot(d2);
    const Real f = d2.dot(r);

    Real s = 0.0f;
    Real t = 0.0f;

    if (a <= Math::Epsilon && e <= Math::Epsilon) {
        c1 = p1;
        c2 = p2;
        return;
    }

    if (a <= Math::Epsilon) {
        s = 0.0f;
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const Real c = d1.dot(r);
        if (e <= Math::Epsilon) {
            t = 0.0f;
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const Real b = d1.dot(d2);
            const Real denom = a * e - b * b;
            if (denom != 0.0f) {
                s = std::clamp((b * f - c * e) / denom, 0.0f, 1.0f);
            } else {
                s = 0.0f;
            }
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }

    c1 = p1 + d1 * s;
    c2 = p2 + d2 * t;
}

// A sphere (local centre c, radius r) against a heightfield, in the
// heightfield's local frame. The terrain is locally its tangent plane, found
// by stepping from the sample under the centre towards the nearest surface
// point (exact on flat ground, close on slopes). n = surface normal (out of
// the terrain), depth > 0 when penetrating.
bool sphereAgainstHeightfield(const HeightfieldData& d, const Math::Vec3& c, Real r, Math::Vec3& n, Real& depth,
                              Math::Vec3& surfacePoint) {
    Real h = 0.0f;
    if (!d.sample(c.x, c.z, h, n)) return false;
    Math::Vec3 surf{c.x, h, c.z};
    for (int it = 0; it < 3; ++it) {
        const Real dist = (c - surf).dot(n);
        const Math::Vec3 foot = c - n * dist;  // nearest point of the tangent plane
        Real h2 = 0.0f;
        Math::Vec3 n2;
        if (!d.sample(foot.x, foot.z, h2, n2)) break;
        surf = Math::Vec3{foot.x, h2, foot.z};
        n = n2;
    }
    const Real dist = (c - surf).dot(n);
    if (dist >= r) return false;
    depth = r - dist;
    surfacePoint = c - n * dist;
    return true;
}

struct HeightfieldContact {
    Math::Vec3 position;
    Math::Vec3 normal;  // from the shape into the terrain (world)
    Real depth;
};

// Adds the deepest (up to 4) contacts to the manifold.
bool addDeepest(std::vector<HeightfieldContact>& contacts, ContactManifold& outManifold) {
    if (contacts.empty()) return false;
    std::sort(contacts.begin(), contacts.end(),
              [](const HeightfieldContact& a, const HeightfieldContact& b) { return a.depth > b.depth; });
    const size_t count = std::min<size_t>(contacts.size(), 4);
    for (size_t i = 0; i < count; ++i) {
        ContactPoint pt;
        pt.position = contacts[i].position;
        pt.normal = contacts[i].normal;
        pt.penetrationDepth = contacts[i].depth;
        outManifold.addPoint(pt);
    }
    return true;
}

void sphereContacts(const HeightfieldData& d, const Math::Transform& tB, const Math::Vec3& worldCentre, Real r,
                    std::vector<HeightfieldContact>& out) {
    const Math::Vec3 c = tB.inverseTransformPoint(worldCentre);
    Math::Vec3 n;
    Real depth = 0.0f;
    Math::Vec3 surface;
    if (!sphereAgainstHeightfield(d, c, r, n, depth, surface)) return;
    out.push_back({tB.transformPoint(surface), -tB.transformVector(n), depth});
}

} // namespace

bool Narrowphase::testSphereHeightfield(
    const SphereShape& sA, const Math::Transform& tA,
    const HeightfieldShape& hB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    if (!hB.data || !hB.data->valid()) return false;
    std::vector<HeightfieldContact> contacts;
    sphereContacts(*hB.data, tB, tA.position, sA.radius, contacts);
    return addDeepest(contacts, outManifold);
}

bool Narrowphase::testCapsuleHeightfield(
    const CapsuleShape& cA, const Math::Transform& tA,
    const HeightfieldShape& hB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    if (!hB.data || !hB.data->valid()) return false;
    const Math::Vec3 axis = tA.rotation.rotate(Math::Vec3::unitY()) * cA.halfHeight;
    std::vector<HeightfieldContact> contacts;
    sphereContacts(*hB.data, tB, tA.position - axis, cA.radius, contacts);
    sphereContacts(*hB.data, tB, tA.position, cA.radius, contacts);
    sphereContacts(*hB.data, tB, tA.position + axis, cA.radius, contacts);
    return addDeepest(contacts, outManifold);
}

bool Narrowphase::testBoxHeightfield(
    const BoxShape& bA, const Math::Transform& tA,
    const HeightfieldShape& hB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    if (!hB.data || !hB.data->valid()) return false;
    const HeightfieldData& d = *hB.data;
    // Points on the box surface (corners, edge midpoints, face centres) under
    // the terrain, pushed out along the surface normal.
    std::vector<HeightfieldContact> contacts;
    const Math::Vec3 h = bA.halfExtents;
    for (int ix = -1; ix <= 1; ++ix)
        for (int iy = -1; iy <= 1; ++iy)
            for (int iz = -1; iz <= 1; ++iz) {
                if (ix == 0 && iy == 0 && iz == 0) continue;
                const Math::Vec3 world = tA.transformPoint(Math::Vec3{h.x * ix, h.y * iy, h.z * iz});
                const Math::Vec3 local = tB.inverseTransformPoint(world);
                Real height = 0.0f;
                Math::Vec3 n;
                if (!d.sample(local.x, local.z, height, n)) continue;
                const Real gap = height - local.y;
                if (gap <= 0.0f) continue;
                contacts.push_back({world, -tB.transformVector(n), gap * n.y});
            }
    return addDeepest(contacts, outManifold);
}

bool Narrowphase::testSphereSphere(
    const SphereShape& sA, const Math::Transform& tA,
    const SphereShape& sB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    const Math::Vec3 delta = tB.position - tA.position;
    const Real distSq = delta.lengthSquared();
    const Real radSum = sA.radius + sB.radius;

    if (distSq >= radSum * radSum) {
        return false;
    }

    const Real dist = std::sqrt(distSq);
    const Math::Vec3 normal = (dist > Math::Epsilon) ? (delta / dist) : Math::Vec3::unitY();
    const Real penetration = radSum - dist;

    ContactPoint pt;
    pt.normal = normal;
    pt.penetrationDepth = penetration;
    pt.position = tA.position + normal * (sA.radius - 0.5f * penetration);

    outManifold.addPoint(pt);
    return true;
}

bool Narrowphase::testSpherePlane(
    const SphereShape& sA, const Math::Transform& tA,
    const PlaneShape& pB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    const Math::Vec3 worldNormal = tB.rotation.rotate(pB.normal).safeNormalize(Math::Vec3::unitY());
    const Math::Vec3 planeOrigin = tB.transformPoint(pB.normal * pB.distance);

    const Real dist = (tA.position - planeOrigin).dot(worldNormal);
    if (dist >= sA.radius) {
        return false;
    }

    const Real penetration = sA.radius - dist;
    ContactPoint pt;
    pt.normal = -worldNormal; // from sphere A towards plane B
    pt.penetrationDepth = penetration;
    pt.position = tA.position - worldNormal * (sA.radius - 0.5f * penetration);

    outManifold.addPoint(pt);
    return true;
}

bool Narrowphase::testSphereBox(
    const SphereShape& sA, const Math::Transform& tA,
    const BoxShape& bB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    // Transform sphere into box local frame
    const Math::Vec3 localSpherePos = tB.inverseTransformPoint(tA.position);

    // Find closest point on box
    const Math::Vec3 closestLocal{
        std::clamp(localSpherePos.x, -bB.halfExtents.x, bB.halfExtents.x),
        std::clamp(localSpherePos.y, -bB.halfExtents.y, bB.halfExtents.y),
        std::clamp(localSpherePos.z, -bB.halfExtents.z, bB.halfExtents.z)
    };

    const Math::Vec3 localDelta = localSpherePos - closestLocal;
    const Real distSq = localDelta.lengthSquared();

    if (distSq >= sA.radius * sA.radius && distSq > Math::Epsilon) {
        return false;
    }

    Math::Vec3 localNormal;
    Real penetration = 0.0f;

    if (distSq > Math::Epsilon) {
        const Real dist = std::sqrt(distSq);
        localNormal = -localDelta / dist; // pointing from sphere to box
        penetration = sA.radius - dist;
    } else {
        // Sphere center is inside box: push out to closest face
        const Real dx = bB.halfExtents.x - std::abs(localSpherePos.x);
        const Real dy = bB.halfExtents.y - std::abs(localSpherePos.y);
        const Real dz = bB.halfExtents.z - std::abs(localSpherePos.z);

        if (dx < dy && dx < dz) {
            localNormal = Math::Vec3{(localSpherePos.x >= 0.0f) ? -1.0f : 1.0f, 0.0f, 0.0f};
            penetration = sA.radius + dx;
        } else if (dy < dz) {
            localNormal = Math::Vec3{0.0f, (localSpherePos.y >= 0.0f) ? -1.0f : 1.0f, 0.0f};
            penetration = sA.radius + dy;
        } else {
            localNormal = Math::Vec3{0.0f, 0.0f, (localSpherePos.z >= 0.0f) ? -1.0f : 1.0f};
            penetration = sA.radius + dz;
        }
    }

    ContactPoint pt;
    pt.normal = tB.transformVector(localNormal).safeNormalize(Math::Vec3::down());
    pt.penetrationDepth = penetration;
    pt.position = tB.transformPoint(closestLocal);

    outManifold.addPoint(pt);
    return true;
}

bool Narrowphase::testBoxPlane(
    const BoxShape& bA, const Math::Transform& tA,
    const PlaneShape& pB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    const Math::Vec3 worldNormal = tB.rotation.rotate(pB.normal).safeNormalize(Math::Vec3::unitY());
    const Math::Vec3 planeOrigin = tB.transformPoint(pB.normal * pB.distance);

    const Math::Vec3 h = bA.halfExtents;
    const Math::Vec3 localCorners[8] = {
        {-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z},
        {h.x, -h.y,  h.z},  {-h.x, -h.y,  h.z},
        {-h.x,  h.y, -h.z}, {h.x,  h.y, -h.z},
        {h.x,  h.y,  h.z},  {-h.x,  h.y,  h.z}
    };

    bool hasContact = false;
    for (const auto& corner : localCorners) {
        const Math::Vec3 worldCorner = tA.transformPoint(corner);
        const Real dist = (worldCorner - planeOrigin).dot(worldNormal);

        if (dist <= 0.0f) {
            ContactPoint pt;
            pt.normal = -worldNormal; // from box A towards plane B
            pt.penetrationDepth = -dist;
            pt.position = worldCorner;
            outManifold.addPoint(pt);
            hasContact = true;
        }
    }

    return hasContact;
}

bool Narrowphase::testBoxBox(
    const BoxShape& bA, const Math::Transform& tA,
    const BoxShape& bB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    // SAT (Separating Axis Theorem) between 2 oriented bounding boxes (OBBs)
    const Math::Mat3 rotA = Math::Mat3::fromQuaternion(tA.rotation);
    const Math::Mat3 rotB = Math::Mat3::fromQuaternion(tB.rotation);

    const Math::Vec3 axesA[3] = {rotA.rows[0], rotA.rows[1], rotA.rows[2]};
    const Math::Vec3 axesB[3] = {rotB.rows[0], rotB.rows[1], rotB.rows[2]};

    const Math::Vec3 delta = tB.position - tA.position;

    Real minOverlap = std::numeric_limits<Real>::infinity();
    Math::Vec3 bestAxis = Math::Vec3::unitY();

    auto checkAxis = [&](const Math::Vec3& rawAxis) -> bool {
        if (rawAxis.lengthSquared() < 1e-5f) {
            return true; // degenerate cross product axis, ignore
        }
        const Math::Vec3 axis = rawAxis.safeNormalize();
        const Real rA = bA.halfExtents.x * std::abs(axis.dot(axesA[0])) +
                        bA.halfExtents.y * std::abs(axis.dot(axesA[1])) +
                        bA.halfExtents.z * std::abs(axis.dot(axesA[2]));

        const Real rB = bB.halfExtents.x * std::abs(axis.dot(axesB[0])) +
                        bB.halfExtents.y * std::abs(axis.dot(axesB[1])) +
                        bB.halfExtents.z * std::abs(axis.dot(axesB[2]));

        const Real projDist = std::abs(delta.dot(axis));
        const Real overlap = (rA + rB) - projDist;
        if (overlap <= 0.0f) {
            return false; // Found separating axis
        }

        if (overlap < minOverlap) {
            minOverlap = overlap;
            bestAxis = (delta.dot(axis) >= 0.0f) ? axis : -axis;
        }
        return true;
    };

    // 3 axes of A
    for (int i = 0; i < 3; ++i) {
        if (!checkAxis(axesA[i])) return false;
    }
    // 3 axes of B
    for (int i = 0; i < 3; ++i) {
        if (!checkAxis(axesB[i])) return false;
    }
    // 9 cross product axes
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (!checkAxis(axesA[i].cross(axesB[j]))) return false;
        }
    }

    ContactPoint pt;
    pt.normal = bestAxis;
    pt.penetrationDepth = minOverlap;
    pt.position = tA.position + bestAxis * (minOverlap * 0.5f);
    outManifold.addPoint(pt);

    return true;
}

bool Narrowphase::testCapsuleCapsule(
    const CapsuleShape& cA, const Math::Transform& tA,
    const CapsuleShape& cB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    const Math::Vec3 axisA = tA.rotation.rotate(Math::Vec3::unitY()) * cA.halfHeight;
    const Math::Vec3 pA1 = tA.position - axisA;
    const Math::Vec3 pA2 = tA.position + axisA;

    const Math::Vec3 axisB = tB.rotation.rotate(Math::Vec3::unitY()) * cB.halfHeight;
    const Math::Vec3 pB1 = tB.position - axisB;
    const Math::Vec3 pB2 = tB.position + axisB;

    Math::Vec3 c1, c2;
    closestPointsSegments(pA1, pA2, pB1, pB2, c1, c2);

    SphereShape s1{cA.radius};
    SphereShape s2{cB.radius};
    Math::Transform tr1{c1, Math::Quat::identity()};
    Math::Transform tr2{c2, Math::Quat::identity()};

    return testSphereSphere(s1, tr1, s2, tr2, outManifold);
}

bool Narrowphase::testCapsulePlane(
    const CapsuleShape& cA, const Math::Transform& tA,
    const PlaneShape& pB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    const Math::Vec3 axisA = tA.rotation.rotate(Math::Vec3::unitY()) * cA.halfHeight;
    const Math::Vec3 pA1 = tA.position - axisA;
    const Math::Vec3 pA2 = tA.position + axisA;

    SphereShape s{cA.radius};
    Math::Transform t1{pA1, Math::Quat::identity()};
    Math::Transform t2{pA2, Math::Quat::identity()};

    const bool hit1 = testSpherePlane(s, t1, pB, tB, outManifold);
    const bool hit2 = testSpherePlane(s, t2, pB, tB, outManifold);

    return hit1 || hit2;
}

bool Narrowphase::testCapsuleSphere(
    const CapsuleShape& cA, const Math::Transform& tA,
    const SphereShape& sB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    const Math::Vec3 axisA = tA.rotation.rotate(Math::Vec3::unitY()) * cA.halfHeight;
    const Math::Vec3 pA1 = tA.position - axisA;
    const Math::Vec3 pA2 = tA.position + axisA;

    // Closest point on segment pA1-pA2 to sphere center tB.position
    const Math::Vec3 ab = pA2 - pA1;
    const Real denom = ab.dot(ab);
    Real t = 0.0f;
    if (denom > Math::Epsilon) {
        t = std::clamp((tB.position - pA1).dot(ab) / denom, 0.0f, 1.0f);
    }
    const Math::Vec3 closestPt = pA1 + ab * t;

    SphereShape sA{cA.radius};
    Math::Transform trA{closestPt, Math::Quat::identity()};
    return testSphereSphere(sA, trA, sB, tB, outManifold);
}

bool Narrowphase::testCollision(
    const ColliderDesc& colA, const Math::Transform& tA,
    const ColliderDesc& colB, const Math::Transform& tB,
    ContactManifold& outManifold) {
    if (!colA.filter.shouldCollide(colB.filter)) {
        return false;
    }

    const Math::Transform worldA = tA * colA.localTransform;
    const Math::Transform worldB = tB * colB.localTransform;

    outManifold.isSensor = colA.filter.isSensor || colB.filter.isSensor;

    return std::visit([&](const auto& shapeA) -> bool {
        return std::visit([&](const auto& shapeB) -> bool {
            using TypeA = std::decay_t<decltype(shapeA)>;
            using TypeB = std::decay_t<decltype(shapeB)>;

            if constexpr (std::is_same_v<TypeA, SphereShape> && std::is_same_v<TypeB, SphereShape>) {
                return testSphereSphere(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, SphereShape> && std::is_same_v<TypeB, PlaneShape>) {
                return testSpherePlane(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, PlaneShape> && std::is_same_v<TypeB, SphereShape>) {
                const bool hit = testSpherePlane(shapeB, worldB, shapeA, worldA, outManifold);
                if (hit) {
                    for (uint8_t i = 0; i < outManifold.pointCount; ++i) {
                        outManifold.points[i].normal = -outManifold.points[i].normal;
                    }
                }
                return hit;
            } else if constexpr (std::is_same_v<TypeA, SphereShape> && std::is_same_v<TypeB, BoxShape>) {
                return testSphereBox(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, BoxShape> && std::is_same_v<TypeB, SphereShape>) {
                const bool hit = testSphereBox(shapeB, worldB, shapeA, worldA, outManifold);
                if (hit) {
                    for (uint8_t i = 0; i < outManifold.pointCount; ++i) {
                        outManifold.points[i].normal = -outManifold.points[i].normal;
                    }
                }
                return hit;
            } else if constexpr (std::is_same_v<TypeA, BoxShape> && std::is_same_v<TypeB, PlaneShape>) {
                return testBoxPlane(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, PlaneShape> && std::is_same_v<TypeB, BoxShape>) {
                const bool hit = testBoxPlane(shapeB, worldB, shapeA, worldA, outManifold);
                if (hit) {
                    for (uint8_t i = 0; i < outManifold.pointCount; ++i) {
                        outManifold.points[i].normal = -outManifold.points[i].normal;
                    }
                }
                return hit;
            } else if constexpr (std::is_same_v<TypeA, BoxShape> && std::is_same_v<TypeB, BoxShape>) {
                return testBoxBox(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, CapsuleShape> && std::is_same_v<TypeB, CapsuleShape>) {
                return testCapsuleCapsule(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, CapsuleShape> && std::is_same_v<TypeB, PlaneShape>) {
                return testCapsulePlane(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, PlaneShape> && std::is_same_v<TypeB, CapsuleShape>) {
                const bool hit = testCapsulePlane(shapeB, worldB, shapeA, worldA, outManifold);
                if (hit) {
                    for (uint8_t i = 0; i < outManifold.pointCount; ++i) {
                        outManifold.points[i].normal = -outManifold.points[i].normal;
                    }
                }
                return hit;
            } else if constexpr (std::is_same_v<TypeA, CapsuleShape> && std::is_same_v<TypeB, SphereShape>) {
                return testCapsuleSphere(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeA, SphereShape> && std::is_same_v<TypeB, CapsuleShape>) {
                const bool hit = testCapsuleSphere(shapeB, worldB, shapeA, worldA, outManifold);
                if (hit) {
                    for (uint8_t i = 0; i < outManifold.pointCount; ++i) {
                        outManifold.points[i].normal = -outManifold.points[i].normal;
                    }
                }
                return hit;
            } else if constexpr (std::is_same_v<TypeB, HeightfieldShape> &&
                                 !std::is_same_v<TypeA, HeightfieldShape> &&
                                 !std::is_same_v<TypeA, PlaneShape> &&
                                 !std::is_same_v<TypeA, std::shared_ptr<CompoundShape>>) {
                if constexpr (std::is_same_v<TypeA, SphereShape>) {
                    return testSphereHeightfield(shapeA, worldA, shapeB, worldB, outManifold);
                } else if constexpr (std::is_same_v<TypeA, BoxShape>) {
                    return testBoxHeightfield(shapeA, worldA, shapeB, worldB, outManifold);
                } else {
                    return testCapsuleHeightfield(shapeA, worldA, shapeB, worldB, outManifold);
                }
            } else if constexpr (std::is_same_v<TypeA, HeightfieldShape> &&
                                 !std::is_same_v<TypeB, HeightfieldShape> &&
                                 !std::is_same_v<TypeB, PlaneShape> &&
                                 !std::is_same_v<TypeB, std::shared_ptr<CompoundShape>>) {
                bool hit = false;
                if constexpr (std::is_same_v<TypeB, SphereShape>) {
                    hit = testSphereHeightfield(shapeB, worldB, shapeA, worldA, outManifold);
                } else if constexpr (std::is_same_v<TypeB, BoxShape>) {
                    hit = testBoxHeightfield(shapeB, worldB, shapeA, worldA, outManifold);
                } else {
                    hit = testCapsuleHeightfield(shapeB, worldB, shapeA, worldA, outManifold);
                }
                if (hit) {
                    for (uint8_t i = 0; i < outManifold.pointCount; ++i) {
                        outManifold.points[i].normal = -outManifold.points[i].normal;
                    }
                }
                return hit;
            } else if constexpr (std::is_same_v<TypeA, std::shared_ptr<CompoundShape>>) {
                if (!shapeA) return false;
                bool hitAny = false;
                for (const auto& child : shapeA->children) {
                    ColliderDesc childCol;
                    childCol.shape = child.shape;
                    childCol.localTransform = child.localTransform;
                    childCol.filter = colA.filter;
                    if (testCollision(childCol, worldA, colB, worldB, outManifold)) {
                        hitAny = true;
                    }
                }
                return hitAny;
            } else if constexpr (std::is_same_v<TypeB, std::shared_ptr<CompoundShape>>) {
                if (!shapeB) return false;
                bool hitAny = false;
                for (const auto& child : shapeB->children) {
                    ColliderDesc childCol;
                    childCol.shape = child.shape;
                    childCol.localTransform = child.localTransform;
                    childCol.filter = colB.filter;
                    if (testCollision(colA, worldA, childCol, worldB, outManifold)) {
                        hitAny = true;
                    }
                }
                return hitAny;
            } else {
                return false;
            }
        }, colB.shape);
    }, colA.shape);
}

} // namespace Luma::CRXSH::Collision
