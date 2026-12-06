#pragma once

#include "Luma/CRXSH/Body.h"
#include "Luma/CRXSH/LinAlg.h"
#include "Luma/Core/Types.h"

// Narrowphase collision for the CRXSH core. A contact Manifold describes how two
// bodies touch: a single world-space normal (pointing from body A toward body
// B) and up to four contact points with penetration depths. Analytic routines
// handle sphere/box/capsule pairs (with multi-point manifolds for stable
// resting), and a GJK + EPA path handles any pair involving a convex hull.

namespace Luma::CRXSH {

inline constexpr i32 kMaxContactPoints = 4;

struct Contact {
    Vec3 point{0, 0, 0};    // world-space contact point
    f32 penetration = 0.0f;  // positive = overlap along the normal
    u32 featureId = 0;       // identifies the feature pair (for warm starting)
};

struct Manifold {
    Vec3 normal{0, 1, 0};    // world space, from A to B
    i32 count = 0;
    Contact points[kMaxContactPoints];

    void Reset() {
        count = 0;
        normal = Vec3{0, 1, 0};
    }
    void Add(const Vec3& p, f32 pen, u32 id) {
        if (count >= kMaxContactPoints) return;
        points[count].point = p;
        points[count].penetration = pen;
        points[count].featureId = id;
        ++count;
    }
};

// Fills `out` and returns true when the two bodies' colliders touch or overlap.
// The normal points from `a` to `b`. Returns false (and leaves `out` empty)
// when they are separated.
bool Collide(const RigidBody& a, const RigidBody& b, Manifold& out);

// --- Geometry helpers (exposed for unit tests) --------------------------------

// Closest point to `p` on the segment [a, b].
Vec3 ClosestPointOnSegment(const Vec3& p, const Vec3& a, const Vec3& b);

// Closest points between segments [p1,q1] and [p2,q2]; outputs the two witness
// points. Returns the squared distance between them.
f32 ClosestPointsBetweenSegments(const Vec3& p1, const Vec3& q1, const Vec3& p2,
                                 const Vec3& q2, Vec3& c1, Vec3& c2);

// --- GJK / EPA (exposed for unit tests) ---------------------------------------

// Boolean intersection test via GJK over the two bodies' support functions.
bool GjkIntersect(const RigidBody& a, const RigidBody& b);

// GJK + EPA: when the shapes overlap, returns true and fills the world-space
// contact normal (A->B), penetration depth, and a contact point.
bool GjkEpaContact(const RigidBody& a, const RigidBody& b, Vec3& normal,
                   f32& depth, Vec3& point);

}  // namespace Luma::CRXSH
