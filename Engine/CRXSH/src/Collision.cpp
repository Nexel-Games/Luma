#include <algorithm>
#include <array>

#include "Luma/CRXSH/Collision.h"
#include "Luma/Math/MathUtils.h"

// Analytic narrowphase for sphere/box/capsule pairs (with multi-point box-box
// manifolds for stable resting) plus a GJK/EPA fallback for any pair involving
// a convex hull. All manifold normals point from body A to body B.

namespace Luma::CRXSH {

// ---- Geometry helpers --------------------------------------------------------

Vec3 ClosestPointOnSegment(const Vec3& p, const Vec3& a, const Vec3& b) {
    Vec3 ab = b - a;
    f32 len2 = Dot(ab, ab);
    if (len2 < 1e-12f) return a;
    f32 t = Math::Clamp(Dot(p - a, ab) / len2, 0.0f, 1.0f);
    return a + ab * t;
}

f32 ClosestPointsBetweenSegments(const Vec3& p1, const Vec3& q1, const Vec3& p2,
                                 const Vec3& q2, Vec3& c1, Vec3& c2) {
    Vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    f32 a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
    f32 s, t;
    if (a < 1e-12f && e < 1e-12f) {
        c1 = p1;
        c2 = p2;
        return LengthSq(c1 - c2);
    }
    if (a < 1e-12f) {
        s = 0.0f;
        t = Math::Clamp(f / e, 0.0f, 1.0f);
    } else {
        f32 c = Dot(d1, r);
        if (e < 1e-12f) {
            t = 0.0f;
            s = Math::Clamp(-c / a, 0.0f, 1.0f);
        } else {
            f32 b = Dot(d1, d2);
            f32 denom = a * e - b * b;
            s = denom > 1e-12f ? Math::Clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = Math::Clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = Math::Clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    c1 = p1 + d1 * s;
    c2 = p2 + d2 * t;
    return LengthSq(c1 - c2);
}

namespace {

constexpr f32 kContactSlop = 0.005f;

struct OBB {
    Vec3 c;
    Vec3 axis[3];
    f32 he[3];
};

OBB MakeOBB(const RigidBody& body) {
    OBB o;
    o.c = body.ShapeCenterWorld();
    Mat3 r = Mat3::FromQuat(body.orientation);
    o.axis[0] = Vec3{r.m[0], r.m[1], r.m[2]};
    o.axis[1] = Vec3{r.m[3], r.m[4], r.m[5]};
    o.axis[2] = Vec3{r.m[6], r.m[7], r.m[8]};
    o.he[0] = body.collider.halfExtents.x;
    o.he[1] = body.collider.halfExtents.y;
    o.he[2] = body.collider.halfExtents.z;
    return o;
}

// Closest point on an OBB to world point p; sets `inside` and an outward unit
// normal (box surface -> p side) when the point is interior.
Vec3 ClosestPointOnOBB(const OBB& box, const Vec3& p, bool& inside, Vec3& outwardNormal) {
    Vec3 d = p - box.c;
    Vec3 result = box.c;
    f32 local[3];
    inside = true;
    for (int i = 0; i < 3; ++i) {
        f32 dist = Dot(d, box.axis[i]);
        if (dist > box.he[i]) {
            dist = box.he[i];
            inside = false;
        } else if (dist < -box.he[i]) {
            dist = -box.he[i];
            inside = false;
        }
        local[i] = dist;
        result = result + box.axis[i] * dist;
    }
    if (inside) {
        // Find the least-penetrated face to push out of.
        int best = 0;
        f32 bestDepth = box.he[0] - Abs(local[0]);
        for (int i = 1; i < 3; ++i) {
            f32 depth = box.he[i] - Abs(local[i]);
            if (depth < bestDepth) {
                bestDepth = depth;
                best = i;
            }
        }
        f32 sign = local[best] >= 0.0f ? 1.0f : -1.0f;
        outwardNormal = box.axis[best] * sign;
    }
    return result;
}

// Sphere (cA, rA) vs sphere (cB, rB). Normal A->B.
bool CollideSphereCore(const Vec3& cA, f32 rA, const Vec3& cB, f32 rB, Manifold& out) {
    Vec3 d = cB - cA;
    f32 dist2 = Dot(d, d);
    f32 r = rA + rB;
    if (dist2 > r * r) return false;
    f32 dist = std::sqrt(dist2);
    Vec3 normal = dist > 1e-6f ? d * (1.0f / dist) : Vec3{0, 1, 0};
    f32 pen = r - dist;
    out.normal = normal;
    Vec3 point = cA + normal * (rA - pen * 0.5f);
    out.Add(point, pen, 0);
    return true;
}

// Sphere (cA, rA) vs box. Normal A->B (sphere -> box).
bool CollideSphereBox(const Vec3& cA, f32 rA, const OBB& box, Manifold& out) {
    bool inside = false;
    Vec3 outward{0, 1, 0};
    Vec3 q = ClosestPointOnOBB(box, cA, inside, outward);
    if (!inside) {
        Vec3 sep = cA - q;  // box surface -> sphere center
        f32 dist2 = Dot(sep, sep);
        if (dist2 > rA * rA) return false;
        f32 dist = std::sqrt(dist2);
        Vec3 nBoxToSphere = dist > 1e-6f ? sep * (1.0f / dist) : outward;
        out.normal = -nBoxToSphere;  // A(sphere) -> B(box)
        f32 pen = rA - dist;
        out.Add(q, pen, 0);
        return true;
    }
    // Center inside the box: push out along the nearest face.
    out.normal = -outward;  // A(sphere) -> B(box)
    // Depth from the sphere center to the face, plus the radius.
    f32 faceDepth = Length(q - cA);
    out.Add(q, rA + faceDepth, 0);
    return true;
}

// 4 world vertices of the face of `box` whose outward normal is sign*axis[ai].
void BoxFace(const OBB& box, int ai, f32 sign, Vec3 verts[4], Vec3& faceCenter,
             int& u, int& v) {
    u = (ai + 1) % 3;
    v = (ai + 2) % 3;
    faceCenter = box.c + box.axis[ai] * (sign * box.he[ai]);
    Vec3 eu = box.axis[u] * box.he[u];
    Vec3 ev = box.axis[v] * box.he[v];
    verts[0] = faceCenter - eu - ev;
    verts[1] = faceCenter + eu - ev;
    verts[2] = faceCenter + eu + ev;
    verts[3] = faceCenter - eu + ev;
}

// Clips polygon `poly` to the half-space Dot(n, x - origin) <= limit.
void ClipToPlane(std::vector<Vec3>& poly, const Vec3& n, const Vec3& origin, f32 limit) {
    if (poly.empty()) return;
    std::vector<Vec3> out;
    out.reserve(poly.size() + 1);
    for (usize i = 0; i < poly.size(); ++i) {
        const Vec3& a = poly[i];
        const Vec3& b = poly[(i + 1) % poly.size()];
        f32 da = Dot(n, a - origin) - limit;
        f32 db = Dot(n, b - origin) - limit;
        if (da <= 0.0f) out.push_back(a);
        if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) {
            f32 t = da / (da - db);
            out.push_back(a + (b - a) * t);
        }
    }
    poly.swap(out);
}

// Box-box via SAT; builds a reference/incident clipped manifold. Normal A->B.
bool CollideBoxBox(const OBB& A, const OBB& B, Manifold& out) {
    Vec3 tWorld = B.c - A.c;

    f32 bestOverlap = 1e30f;
    int bestType = -1;   // 0 = face A, 1 = face B, 2 = edge
    int bestIndex = 0;   // axis index (face) or i*3+j (edge)
    Vec3 bestNormal{0, 1, 0};  // A->B
    bool separated = false;

    // Projection radius of an OBB onto a unit axis n.
    auto projRadius = [](const OBB& o, const Vec3& n) {
        return o.he[0] * Abs(Dot(o.axis[0], n)) + o.he[1] * Abs(Dot(o.axis[1], n)) +
               o.he[2] * Abs(Dot(o.axis[2], n));
    };
    // Tests one candidate axis (any length). Everything is evaluated on the
    // normalized axis so face and edge overlaps are directly comparable.
    auto testAxis = [&](const Vec3& axis, int type, int index) {
        f32 len = Length(axis);
        if (len < 1e-6f) return;  // degenerate (parallel edges) -> not separating
        Vec3 n = axis * (1.0f / len);
        f32 dist = Dot(tWorld, n);
        f32 overlap = projRadius(A, n) + projRadius(B, n) - Abs(dist);
        if (overlap < 0.0f) {
            separated = true;
            return;
        }
        if (overlap < bestOverlap) {
            bestOverlap = overlap;
            bestType = type;
            bestIndex = index;
            bestNormal = n * (dist >= 0.0f ? 1.0f : -1.0f);
        }
    };

    for (int i = 0; i < 3 && !separated; ++i) testAxis(A.axis[i], 0, i);
    for (int j = 0; j < 3 && !separated; ++j) testAxis(B.axis[j], 1, j);
    for (int i = 0; i < 3 && !separated; ++i)
        for (int j = 0; j < 3 && !separated; ++j)
            testAxis(Cross(A.axis[i], B.axis[j]), 2, i * 3 + j);

    if (separated || bestType < 0) return false;
    out.normal = bestNormal;  // A->B

    if (bestType == 2) {
        // Edge-edge: closest points between the two involved edges.
        int i = bestIndex / 3, j = bestIndex % 3;
        // Pick the edge of A along axis i, offset by the other two axes toward B.
        Vec3 pa = A.c, pb = B.c;
        for (int k = 0; k < 3; ++k) {
            if (k == i) continue;
            f32 s = Dot(A.axis[k], bestNormal) >= 0.0f ? A.he[k] : -A.he[k];
            pa = pa + A.axis[k] * s;
        }
        for (int k = 0; k < 3; ++k) {
            if (k == j) continue;
            f32 s = Dot(B.axis[k], bestNormal) >= 0.0f ? -B.he[k] : B.he[k];
            pb = pb + B.axis[k] * s;
        }
        Vec3 c1, c2;
        ClosestPointsBetweenSegments(pa - A.axis[i] * A.he[i], pa + A.axis[i] * A.he[i],
                                     pb - B.axis[j] * B.he[j], pb + B.axis[j] * B.he[j], c1,
                                     c2);
        out.Add((c1 + c2) * 0.5f, bestOverlap, 0xE000u + static_cast<u32>(bestIndex));
        return true;
    }

    // Face case: reference box owns the chosen face; incident is the other.
    bool refIsA = (bestType == 0);
    const OBB& ref = refIsA ? A : B;
    const OBB& inc = refIsA ? B : A;
    // Reference face normal pointing toward the incident box.
    Vec3 refNormal = refIsA ? bestNormal : -bestNormal;
    int refAxis = bestIndex;
    f32 refSign = Dot(refNormal, ref.axis[refAxis]) >= 0.0f ? 1.0f : -1.0f;

    // Incident face: most anti-parallel to the reference normal.
    int incAxis = 0;
    f32 minDot = 1e30f;
    for (int k = 0; k < 3; ++k) {
        f32 ad = Abs(Dot(inc.axis[k], refNormal));
        if (-ad < minDot) {
            minDot = -ad;
            incAxis = k;
        }
    }
    f32 incSign = Dot(inc.axis[incAxis], refNormal) >= 0.0f ? -1.0f : 1.0f;

    Vec3 refVerts[4], refCenter;
    int ru, rv;
    BoxFace(ref, refAxis, refSign, refVerts, refCenter, ru, rv);
    Vec3 incVerts[4], incCenter;
    int iu, iv;
    BoxFace(inc, incAxis, incSign, incVerts, incCenter, iu, iv);

    std::vector<Vec3> poly(incVerts, incVerts + 4);
    // Clip against the 4 side planes of the reference face.
    ClipToPlane(poly, ref.axis[ru], refCenter, ref.he[ru]);
    ClipToPlane(poly, -ref.axis[ru], refCenter, ref.he[ru]);
    ClipToPlane(poly, ref.axis[rv], refCenter, ref.he[rv]);
    ClipToPlane(poly, -ref.axis[rv], refCenter, ref.he[rv]);

    // Keep points below the reference face; penetration = -sep along refNormal.
    i32 added = 0;
    for (usize k = 0; k < poly.size() && added < kMaxContactPoints; ++k) {
        f32 sep = Dot(refNormal, poly[k] - refCenter);
        if (sep <= kContactSlop) {
            f32 pen = -sep;
            if (pen < 0.0f) pen = 0.0f;
            u32 id = (static_cast<u32>(refAxis) << 24) | (static_cast<u32>(incAxis) << 16) |
                     static_cast<u32>(k);
            out.Add(poly[k], pen, id);
            ++added;
        }
    }
    if (added == 0) {
        // Fallback: use the SAT overlap at the face center.
        out.Add(refCenter, bestOverlap, 0xF000u);
    }
    return true;
}

// Capsule world segment endpoints.
void CapsuleSegment(const RigidBody& body, Vec3& a, Vec3& b) {
    Vec3 up = body.orientation.Rotate(Vec3{0, body.collider.halfHeight, 0});
    Vec3 c = body.ShapeCenterWorld();
    a = c + up;
    b = c - up;
}

bool IsSphere(const RigidBody& b) { return b.collider.type == ShapeType::Sphere; }
bool IsBox(const RigidBody& b) { return b.collider.type == ShapeType::Box; }
bool IsCapsule(const RigidBody& b) { return b.collider.type == ShapeType::Capsule; }

}  // namespace

bool Collide(const RigidBody& a, const RigidBody& b, Manifold& out) {
    out.Reset();

    // Sphere-sphere.
    if (IsSphere(a) && IsSphere(b)) {
        return CollideSphereCore(a.ShapeCenterWorld(), a.collider.radius,
                                 b.ShapeCenterWorld(), b.collider.radius, out);
    }
    // Sphere-box / box-sphere.
    if (IsSphere(a) && IsBox(b)) {
        return CollideSphereBox(a.ShapeCenterWorld(), a.collider.radius, MakeOBB(b), out);
    }
    if (IsBox(a) && IsSphere(b)) {
        bool hit = CollideSphereBox(b.ShapeCenterWorld(), b.collider.radius, MakeOBB(a), out);
        out.normal = -out.normal;  // flip to A->B
        return hit;
    }
    // Sphere-capsule / capsule-sphere.
    if (IsSphere(a) && IsCapsule(b)) {
        Vec3 ca, cb;
        CapsuleSegment(b, ca, cb);
        Vec3 q = ClosestPointOnSegment(a.ShapeCenterWorld(), ca, cb);
        return CollideSphereCore(a.ShapeCenterWorld(), a.collider.radius, q,
                                 b.collider.radius, out);
    }
    if (IsCapsule(a) && IsSphere(b)) {
        Vec3 ca, cb;
        CapsuleSegment(a, ca, cb);
        Vec3 q = ClosestPointOnSegment(b.ShapeCenterWorld(), ca, cb);
        bool hit = CollideSphereCore(b.ShapeCenterWorld(), b.collider.radius, q,
                                     a.collider.radius, out);
        out.normal = -out.normal;
        return hit;
    }
    // Capsule-capsule.
    if (IsCapsule(a) && IsCapsule(b)) {
        Vec3 a0, a1, b0, b1, c1, c2;
        CapsuleSegment(a, a0, a1);
        CapsuleSegment(b, b0, b1);
        ClosestPointsBetweenSegments(a0, a1, b0, b1, c1, c2);
        return CollideSphereCore(c1, a.collider.radius, c2, b.collider.radius, out);
    }
    // Capsule-box / box-capsule (reduced to a sphere at the segment's closest
    // point to the box).
    if (IsCapsule(a) && IsBox(b)) {
        OBB box = MakeOBB(b);
        Vec3 a0, a1;
        CapsuleSegment(a, a0, a1);
        Vec3 segPt = ClosestPointOnSegment(box.c, a0, a1);
        bool inside = false;
        Vec3 outward{0, 1, 0};
        Vec3 q = ClosestPointOnOBB(box, segPt, inside, outward);
        Vec3 refOnSeg = ClosestPointOnSegment(q, a0, a1);
        return CollideSphereBox(refOnSeg, a.collider.radius, box, out);
    }
    if (IsBox(a) && IsCapsule(b)) {
        OBB box = MakeOBB(a);
        Vec3 b0, b1;
        CapsuleSegment(b, b0, b1);
        Vec3 segPt = ClosestPointOnSegment(box.c, b0, b1);
        bool inside = false;
        Vec3 outward{0, 1, 0};
        Vec3 q = ClosestPointOnOBB(box, segPt, inside, outward);
        Vec3 refOnSeg = ClosestPointOnSegment(q, b0, b1);
        bool hit = CollideSphereBox(refOnSeg, b.collider.radius, box, out);
        out.normal = -out.normal;
        return hit;
    }
    // Box-box.
    if (IsBox(a) && IsBox(b)) {
        return CollideBoxBox(MakeOBB(a), MakeOBB(b), out);
    }

    // Anything involving a convex hull: GJK + EPA (single contact point).
    Vec3 normal, point;
    f32 depth;
    if (GjkEpaContact(a, b, normal, depth, point)) {
        if (depth <= 0.0f) return false;
        out.normal = normal;
        out.Add(point, depth, 0);
        return true;
    }
    return false;
}

}  // namespace Luma::CRXSH
