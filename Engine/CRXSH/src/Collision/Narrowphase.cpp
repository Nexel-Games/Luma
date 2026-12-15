#include <Luma/CRXSH/Collision/Narrowphase.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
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

// --- Convex hull collision (GJK + EPA over shape support functions) -------
//
// Any collision pair involving a ConvexShape (against Sphere/Box/Capsule/Convex)
// is resolved generically through GJK (intersection) + EPA (penetration normal
// and depth). Convex-vs-Plane and Convex-vs-Heightfield are handled by testing
// the hull's vertices against the half-space / terrain surface, like the box
// paths. Scale is baked into the hull points at build time, so the shape support
// needs only the body transform.

using SupportFn = std::function<Math::Vec3(const Math::Vec3&)>;

template <class T>
constexpr bool isBoundedConvex() {
    return std::is_same_v<T, SphereShape> || std::is_same_v<T, BoxShape> ||
           std::is_same_v<T, CapsuleShape> || std::is_same_v<T, ConvexShape>;
}

Math::Vec3 shapeSupportWorld(const ConvexShape& c, const Math::Transform& tf, const Math::Vec3& dir) {
    return tf.transformPoint(c.support(tf.inverseTransformVector(dir)));
}
Math::Vec3 shapeSupportWorld(const SphereShape& s, const Math::Transform& tf, const Math::Vec3& dir) {
    return tf.position + dir.safeNormalize(Math::Vec3::unitY()) * s.radius;
}
Math::Vec3 shapeSupportWorld(const BoxShape& b, const Math::Transform& tf, const Math::Vec3& dir) {
    const Math::Vec3 ld = tf.inverseTransformVector(dir);
    return tf.transformPoint(Math::Vec3{ld.x >= 0.0f ? b.halfExtents.x : -b.halfExtents.x,
                                        ld.y >= 0.0f ? b.halfExtents.y : -b.halfExtents.y,
                                        ld.z >= 0.0f ? b.halfExtents.z : -b.halfExtents.z});
}
Math::Vec3 shapeSupportWorld(const CapsuleShape& c, const Math::Transform& tf, const Math::Vec3& dir) {
    const Math::Vec3 ld = tf.inverseTransformVector(dir);
    const Math::Vec3 seg =
        ld.y >= 0.0f ? Math::Vec3{0.0f, c.halfHeight, 0.0f} : Math::Vec3{0.0f, -c.halfHeight, 0.0f};
    return tf.transformPoint(seg + ld.safeNormalize(Math::Vec3::unitY()) * c.radius);
}

struct MinkVert {
    Math::Vec3 v;    // support on A minus support on B (Minkowski difference point)
    Math::Vec3 onA;  // the support point on A (world), to recover a contact point
};

MinkVert minkSupport(const SupportFn& a, const SupportFn& b, const Math::Vec3& dir) {
    const Math::Vec3 pa = a(dir);
    const Math::Vec3 pb = b(-dir);
    return {pa - pb, pa};
}

constexpr Real kGjkEps = 1e-8f;

bool sameDir(const Math::Vec3& a, const Math::Vec3& b) { return a.dot(b) > 0.0f; }

// Evolves the simplex toward the origin; returns true once it encloses it.
bool doSimplex(std::vector<MinkVert>& s, Math::Vec3& dir) {
    if (s.size() == 2) {
        const Math::Vec3 a = s[1].v, b = s[0].v;
        const Math::Vec3 ab = b - a, ao = -a;
        if (sameDir(ab, ao)) {
            dir = ab.cross(ao).cross(ab);
        } else {
            s = {s[1]};
            dir = ao;
        }
        if (dir.lengthSquared() < kGjkEps) dir = ab.cross(Math::Vec3{1, 0, 0});
        if (dir.lengthSquared() < kGjkEps) dir = ab.cross(Math::Vec3{0, 1, 0});
        return false;
    }
    if (s.size() == 3) {
        const Math::Vec3 a = s[2].v, b = s[1].v, c = s[0].v;
        const Math::Vec3 ab = b - a, ac = c - a, ao = -a;
        const Math::Vec3 abc = ab.cross(ac);
        if (sameDir(abc.cross(ac), ao)) {
            if (sameDir(ac, ao)) {
                s = {s[0], s[2]};
                dir = ac.cross(ao).cross(ac);
            } else {
                s = {s[1], s[2]};
                return doSimplex(s, dir);
            }
        } else if (sameDir(ab.cross(abc), ao)) {
            s = {s[1], s[2]};
            return doSimplex(s, dir);
        } else {
            if (sameDir(abc, ao)) {
                dir = abc;
            } else {
                s = {s[1], s[0], s[2]};
                dir = -abc;
            }
        }
        return false;
    }
    const Math::Vec3 a = s[3].v, b = s[2].v, c = s[1].v, d = s[0].v;
    const Math::Vec3 ao = -a;
    const Math::Vec3 abc = (b - a).cross(c - a);
    const Math::Vec3 acd = (c - a).cross(d - a);
    const Math::Vec3 adb = (d - a).cross(b - a);
    if (sameDir(abc, ao)) { s = {s[1], s[2], s[3]}; return doSimplex(s, dir); }
    if (sameDir(acd, ao)) { s = {s[0], s[1], s[3]}; return doSimplex(s, dir); }
    if (sameDir(adb, ao)) { s = {s[2], s[0], s[3]}; return doSimplex(s, dir); }
    return true;
}

struct EpaFace {
    int a, b, c;
    Math::Vec3 normal;
    Real distance;
};

EpaFace makeFace(const std::vector<MinkVert>& v, int a, int b, int c) {
    EpaFace f{a, b, c, Math::Vec3{0, 0, 0}, 0.0f};
    f.normal = (v[b].v - v[a].v).cross(v[c].v - v[a].v).safeNormalize(Math::Vec3::unitY());
    f.distance = f.normal.dot(v[a].v);
    if (f.distance < 0.0f) {
        f.normal = -f.normal;
        f.distance = -f.distance;
        std::swap(f.b, f.c);
    }
    return f;
}

// Returns true on penetration, with `normal` pointing from A toward B, `depth`
// the penetration depth and `point` a representative world contact point.
bool gjkEpaContact(const SupportFn& a, const SupportFn& b, const Math::Vec3& cA, const Math::Vec3& cB,
                   Math::Vec3& normal, Real& depth, Math::Vec3& point) {
    Math::Vec3 dir = cB - cA;
    if (dir.lengthSquared() < kGjkEps) dir = Math::Vec3{1, 0, 0};
    std::vector<MinkVert> simplex;
    simplex.push_back(minkSupport(a, b, dir));
    dir = -simplex[0].v;
    bool enclosed = false;
    for (int it = 0; it < 64; ++it) {
        if (dir.lengthSquared() < kGjkEps) { enclosed = true; break; }
        MinkVert s = minkSupport(a, b, dir);
        if (s.v.dot(dir) < 0.0f) return false;  // separated
        simplex.push_back(s);
        if (doSimplex(simplex, dir)) { enclosed = true; break; }
    }
    if (!enclosed || simplex.size() < 4) return false;

    std::vector<MinkVert> verts = simplex;
    std::vector<EpaFace> faces;
    faces.push_back(makeFace(verts, 0, 1, 2));
    faces.push_back(makeFace(verts, 0, 2, 3));
    faces.push_back(makeFace(verts, 0, 3, 1));
    faces.push_back(makeFace(verts, 1, 3, 2));

    EpaFace closest = faces[0];
    for (int it = 0; it < 64; ++it) {
        size_t best = 0;
        for (size_t i = 1; i < faces.size(); ++i)
            if (faces[i].distance < faces[best].distance) best = i;
        closest = faces[best];

        MinkVert s = minkSupport(a, b, closest.normal);
        const Real d = s.v.dot(closest.normal);
        if (d - closest.distance < 1e-4f) break;

        const int newIndex = static_cast<int>(verts.size());
        verts.push_back(s);
        std::vector<std::array<int, 2>> edges;
        auto addEdge = [&](int e0, int e1) {
            for (auto itE = edges.begin(); itE != edges.end(); ++itE) {
                if ((*itE)[0] == e1 && (*itE)[1] == e0) { edges.erase(itE); return; }
            }
            edges.push_back({{e0, e1}});
        };
        for (auto itF = faces.begin(); itF != faces.end();) {
            if (itF->normal.dot(s.v - verts[static_cast<size_t>(itF->a)].v) > 0.0f) {
                addEdge(itF->a, itF->b);
                addEdge(itF->b, itF->c);
                addEdge(itF->c, itF->a);
                itF = faces.erase(itF);
            } else {
                ++itF;
            }
        }
        for (const auto& e : edges) faces.push_back(makeFace(verts, e[0], e[1], newIndex));
        if (faces.empty()) break;
    }

    normal = closest.normal;
    depth = closest.distance;

    const Math::Vec3 pa = closest.normal * closest.distance;
    const MinkVert& va = verts[static_cast<size_t>(closest.a)];
    const MinkVert& vb = verts[static_cast<size_t>(closest.b)];
    const MinkVert& vc = verts[static_cast<size_t>(closest.c)];
    const Math::Vec3 e0 = vb.v - va.v, e1 = vc.v - va.v, e2 = pa - va.v;
    const Real d00 = e0.dot(e0), d01 = e0.dot(e1), d11 = e1.dot(e1);
    const Real d20 = e2.dot(e0), d21 = e2.dot(e1);
    const Real den = d00 * d11 - d01 * d01;
    Real bv = 0.0f, bw = 0.0f;
    if (std::fabs(den) > kGjkEps) {
        bv = (d11 * d20 - d01 * d21) / den;
        bw = (d00 * d21 - d01 * d20) / den;
    }
    const Real bu = 1.0f - bv - bw;
    const Math::Vec3 contactOnA = va.onA * bu + vb.onA * bv + vc.onA * bw;
    point = contactOnA - normal * (depth * 0.5f);
    return true;
}

template <class ShapeA, class ShapeB>
bool testConvexPair(const ShapeA& sA, const Math::Transform& tA, const ShapeB& sB,
                    const Math::Transform& tB, ContactManifold& out) {
    const SupportFn supA = [&](const Math::Vec3& d) { return shapeSupportWorld(sA, tA, d); };
    const SupportFn supB = [&](const Math::Vec3& d) { return shapeSupportWorld(sB, tB, d); };
    Math::Vec3 n, p;
    Real depth = 0.0f;
    if (!gjkEpaContact(supA, supB, tA.position, tB.position, n, depth, p)) return false;
    if (depth <= 0.0f) return false;
    ContactPoint pt;
    pt.normal = n;  // from A toward B
    pt.penetrationDepth = depth;
    pt.position = p;
    out.addPoint(pt);
    return true;
}

// Convex hull vs an (infinite) plane: every hull vertex below the plane is a
// contact. `flip` negates the normal when the convex is body B.
bool testConvexPlane(const ConvexShape& c, const Math::Transform& tC, const PlaneShape& pl,
                     const Math::Transform& tPl, ContactManifold& out, bool flip) {
    const Math::Vec3 wn = tPl.rotation.rotate(pl.normal).safeNormalize(Math::Vec3::unitY());
    const Math::Vec3 origin = tPl.transformPoint(pl.normal * pl.distance);
    std::vector<HeightfieldContact> contacts;
    for (const Math::Vec3& lp : c.points) {
        const Math::Vec3 w = tC.transformPoint(lp);
        const Real dist = (w - origin).dot(wn);
        if (dist >= 0.0f) continue;
        contacts.push_back({w, flip ? wn : -wn, -dist});  // -wn = from convex into plane
    }
    return addDeepest(contacts, out);
}

// Convex hull vs terrain: hull vertices under the surface are contacts.
bool testConvexHeightfield(const ConvexShape& c, const Math::Transform& tC, const HeightfieldShape& hB,
                           const Math::Transform& tB, ContactManifold& out, bool flip) {
    if (!hB.data || !hB.data->valid()) return false;
    const HeightfieldData& d = *hB.data;
    std::vector<HeightfieldContact> contacts;
    for (const Math::Vec3& lp : c.points) {
        const Math::Vec3 world = tC.transformPoint(lp);
        const Math::Vec3 local = tB.inverseTransformPoint(world);
        Real height = 0.0f;
        Math::Vec3 n;
        if (!d.sample(local.x, local.z, height, n)) continue;
        const Real gap = height - local.y;
        if (gap <= 0.0f) continue;
        const Math::Vec3 nrm = -tB.transformVector(n);
        contacts.push_back({world, flip ? -nrm : nrm, gap * n.y});
    }
    return addDeepest(contacts, out);
}

// Bounded convex (sphere/box/capsule/hull) vs a static triangle mesh. The
// moving shape's world AABB is mapped into mesh-local space, the BVH yields the
// overlapping triangles, and each is resolved as a 3-point convex through the
// shared GJK + EPA path. Contacts accumulate and the deepest (up to 4) form the
// manifold. `flip` negates the normal when the triangle mesh is body A, so the
// manifold normal always points from A toward B.
template <class ConvexT>
bool testConvexTriangleMesh(const ConvexT& convex, const Math::Transform& tConvex,
                            const TriangleMeshShape& mesh, const Math::Transform& tMesh,
                            ContactManifold& out, bool flip) {
    if (!mesh.data || !mesh.data->valid() || mesh.data->nodes.empty()) return false;
    const TriangleMeshData& md = *mesh.data;

    // World AABB of the convex -> mesh-local AABB (transform the 8 corners).
    const Math::AABB worldBox = convex.computeLocalAABB().transformed(tConvex);
    if (!worldBox.isValid()) return false;
    const Math::Vec3 lo = worldBox.min, hi = worldBox.max;
    Math::AABB meshLocalBox;
    for (int corner = 0; corner < 8; ++corner) {
        const Math::Vec3 w{(corner & 1) ? hi.x : lo.x, (corner & 2) ? hi.y : lo.y,
                           (corner & 4) ? hi.z : lo.z};
        meshLocalBox.encapsulate(tMesh.inverseTransformPoint(w));
    }

    std::vector<uint32_t> tris;
    md.queryAABB(meshLocalBox, tris);
    if (tris.empty()) return false;

    const SupportFn supConvex = [&](const Math::Vec3& dir) { return shapeSupportWorld(convex, tConvex, dir); };

    std::vector<HeightfieldContact> contacts;
    contacts.reserve(tris.size());
    for (uint32_t tri : tris) {
        Math::Vec3 a, b, c;
        md.triangle(tri, a, b, c);
        const Math::Vec3 wa = tMesh.transformPoint(a);
        const Math::Vec3 wb = tMesh.transformPoint(b);
        const Math::Vec3 wc = tMesh.transformPoint(c);
        if ((wb - wa).cross(wc - wa).lengthSquared() < 1e-12f) continue;  // degenerate

        ConvexShape triShape;
        triShape.points = {wa, wb, wc};  // already world space
        const SupportFn supTri = [&](const Math::Vec3& dir) { return triShape.support(dir); };

        const Math::Vec3 triCenter = (wa + wb + wc) * (Real(1) / Real(3));
        Math::Vec3 n, p;
        Real depth = 0.0f;
        if (!gjkEpaContact(supConvex, supTri, tConvex.position, triCenter, n, depth, p)) continue;
        if (depth <= 0.0f) continue;
        // n points from the convex (A) toward the triangle (B).
        contacts.push_back({p, flip ? -n : n, depth});
    }
    return addDeepest(contacts, out);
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
            } else if constexpr (std::is_same_v<TypeA, ConvexShape> && std::is_same_v<TypeB, PlaneShape>) {
                return testConvexPlane(shapeA, worldA, shapeB, worldB, outManifold, false);
            } else if constexpr (std::is_same_v<TypeA, PlaneShape> && std::is_same_v<TypeB, ConvexShape>) {
                return testConvexPlane(shapeB, worldB, shapeA, worldA, outManifold, true);
            } else if constexpr (std::is_same_v<TypeA, ConvexShape> && std::is_same_v<TypeB, HeightfieldShape>) {
                return testConvexHeightfield(shapeA, worldA, shapeB, worldB, outManifold, false);
            } else if constexpr (std::is_same_v<TypeA, HeightfieldShape> && std::is_same_v<TypeB, ConvexShape>) {
                return testConvexHeightfield(shapeB, worldB, shapeA, worldA, outManifold, true);
            } else if constexpr ((std::is_same_v<TypeA, ConvexShape> || std::is_same_v<TypeB, ConvexShape>) &&
                                 isBoundedConvex<TypeA>() && isBoundedConvex<TypeB>()) {
                return testConvexPair(shapeA, worldA, shapeB, worldB, outManifold);
            } else if constexpr (std::is_same_v<TypeB, HeightfieldShape> &&
                                 !std::is_same_v<TypeA, HeightfieldShape> &&
                                 !std::is_same_v<TypeA, PlaneShape> &&
                                 !std::is_same_v<TypeA, ConvexShape> &&
                                 !std::is_same_v<TypeA, TriangleMeshShape> &&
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
                                 !std::is_same_v<TypeB, ConvexShape> &&
                                 !std::is_same_v<TypeB, TriangleMeshShape> &&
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
            } else if constexpr (std::is_same_v<TypeB, TriangleMeshShape> && isBoundedConvex<TypeA>()) {
                return testConvexTriangleMesh(shapeA, worldA, shapeB, worldB, outManifold, false);
            } else if constexpr (std::is_same_v<TypeA, TriangleMeshShape> && isBoundedConvex<TypeB>()) {
                return testConvexTriangleMesh(shapeB, worldB, shapeA, worldA, outManifold, true);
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
