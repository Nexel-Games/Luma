#include <array>
#include <utility>
#include <vector>

#include "Luma/CRXSH/Collision.h"
#include "Luma/CRXSH/LinAlg.h"

// Gilbert-Johnson-Keerthi intersection test plus Expanding Polytope Algorithm
// for penetration depth. Both operate purely on the bodies' support functions,
// so they work for any convex collider (box, sphere, capsule, convex hull).

namespace Luma::CRXSH {
namespace {

// A vertex of the Minkowski difference A (-) B, with the witness points on each
// body kept so a contact point can be recovered after EPA.
struct SupportVertex {
    Vec3 v;    // support on A - support on B (Minkowski point)
    Vec3 onA;  // support point on A (world)
};

SupportVertex Support(const RigidBody& a, const RigidBody& b, const Vec3& dir) {
    SupportVertex s;
    Vec3 pa = a.Support(dir);
    Vec3 pb = b.Support(-dir);
    s.v = pa - pb;
    s.onA = pa;
    return s;
}

constexpr f32 kEpsilon = 1e-8f;

// ---- GJK ---------------------------------------------------------------------

// Updates the simplex toward the origin and returns the next search direction.
// Returns true when the simplex is a tetrahedron enclosing the origin.
bool DoSimplex(std::vector<SupportVertex>& simplex, Vec3& dir) {
    auto sameDir = [](const Vec3& a, const Vec3& b) { return Dot(a, b) > 0.0f; };

    if (simplex.size() == 2) {
        Vec3 a = simplex[1].v, b = simplex[0].v;
        Vec3 ab = b - a, ao = -a;
        if (sameDir(ab, ao)) {
            dir = Cross(Cross(ab, ao), ab);
        } else {
            simplex = {simplex[1]};
            dir = ao;
        }
        if (LengthSq(dir) < kEpsilon) dir = Cross(ab, Vec3{1, 0, 0});
        if (LengthSq(dir) < kEpsilon) dir = Cross(ab, Vec3{0, 1, 0});
        return false;
    }

    if (simplex.size() == 3) {
        Vec3 a = simplex[2].v, b = simplex[1].v, c = simplex[0].v;
        Vec3 ab = b - a, ac = c - a, ao = -a;
        Vec3 abc = Cross(ab, ac);
        if (sameDir(Cross(abc, ac), ao)) {
            if (sameDir(ac, ao)) {
                simplex = {simplex[0], simplex[2]};  // c, a
                dir = Cross(Cross(ac, ao), ac);
            } else {
                simplex = {simplex[1], simplex[2]};  // b, a
                return DoSimplex(simplex, dir);
            }
        } else if (sameDir(Cross(ab, abc), ao)) {
            simplex = {simplex[1], simplex[2]};  // b, a
            return DoSimplex(simplex, dir);
        } else {
            if (sameDir(abc, ao)) {
                dir = abc;
            } else {
                simplex = {simplex[1], simplex[0], simplex[2]};  // swap winding
                dir = -abc;
            }
        }
        return false;
    }

    // Tetrahedron (4 points).
    Vec3 a = simplex[3].v, b = simplex[2].v, c = simplex[1].v, d = simplex[0].v;
    Vec3 ao = -a;
    Vec3 abc = Cross(b - a, c - a);
    Vec3 acd = Cross(c - a, d - a);
    Vec3 adb = Cross(d - a, b - a);
    if (sameDir(abc, ao)) {
        simplex = {simplex[1], simplex[2], simplex[3]};  // c, b, a
        return DoSimplex(simplex, dir);
    }
    if (sameDir(acd, ao)) {
        simplex = {simplex[0], simplex[1], simplex[3]};  // d, c, a
        return DoSimplex(simplex, dir);
    }
    if (sameDir(adb, ao)) {
        simplex = {simplex[2], simplex[0], simplex[3]};  // b, d, a
        return DoSimplex(simplex, dir);
    }
    return true;  // origin inside the tetrahedron
}

}  // namespace

bool GjkIntersect(const RigidBody& a, const RigidBody& b) {
    Vec3 dir = b.ShapeCenterWorld() - a.ShapeCenterWorld();
    if (LengthSq(dir) < kEpsilon) dir = Vec3{1, 0, 0};
    std::vector<SupportVertex> simplex;
    simplex.push_back(Support(a, b, dir));
    dir = -simplex[0].v;
    for (int iter = 0; iter < 64; ++iter) {
        if (LengthSq(dir) < kEpsilon) return true;  // origin on the simplex
        SupportVertex s = Support(a, b, dir);
        if (Dot(s.v, dir) < 0.0f) return false;  // no overlap past the origin
        simplex.push_back(s);
        if (DoSimplex(simplex, dir)) return true;
    }
    return false;
}

namespace {

// ---- EPA ---------------------------------------------------------------------

struct Face {
    i32 a, b, c;
    Vec3 normal;   // outward unit normal
    f32 distance;  // distance from origin to the face plane
};

Face MakeFace(const std::vector<SupportVertex>& verts, i32 a, i32 b, i32 c) {
    Face f{a, b, c, Vec3{0, 0, 0}, 0.0f};
    Vec3 n = Cross(verts[static_cast<usize>(b)].v - verts[static_cast<usize>(a)].v,
                   verts[static_cast<usize>(c)].v - verts[static_cast<usize>(a)].v);
    f.normal = NormalizeOr(n, Vec3{0, 1, 0});
    f.distance = Dot(f.normal, verts[static_cast<usize>(a)].v);
    // Ensure the normal points away from the origin.
    if (f.distance < 0.0f) {
        f.normal = -f.normal;
        f.distance = -f.distance;
        std::swap(f.b, f.c);
    }
    return f;
}

}  // namespace

bool GjkEpaContact(const RigidBody& a, const RigidBody& b, Vec3& normal, f32& depth,
                   Vec3& point) {
    // Rebuild an enclosing tetrahedron via GJK first.
    Vec3 dir = b.ShapeCenterWorld() - a.ShapeCenterWorld();
    if (LengthSq(dir) < kEpsilon) dir = Vec3{1, 0, 0};
    std::vector<SupportVertex> simplex;
    simplex.push_back(Support(a, b, dir));
    dir = -simplex[0].v;
    bool enclosed = false;
    for (int iter = 0; iter < 64; ++iter) {
        if (LengthSq(dir) < kEpsilon) {
            enclosed = true;
            break;
        }
        SupportVertex s = Support(a, b, dir);
        if (Dot(s.v, dir) < 0.0f) return false;
        simplex.push_back(s);
        if (DoSimplex(simplex, dir)) {
            enclosed = true;
            break;
        }
    }
    if (!enclosed || simplex.size() < 4) {
        // Degenerate (e.g. a shallow touch); fall back to a center-based normal.
        if (simplex.size() < 4) return false;
    }

    std::vector<SupportVertex> verts = simplex;
    std::vector<Face> faces;
    faces.push_back(MakeFace(verts, 0, 1, 2));
    faces.push_back(MakeFace(verts, 0, 2, 3));
    faces.push_back(MakeFace(verts, 0, 3, 1));
    faces.push_back(MakeFace(verts, 1, 3, 2));

    Face closest = faces[0];
    for (int iter = 0; iter < 64; ++iter) {
        // Find the face nearest the origin.
        usize best = 0;
        for (usize i = 1; i < faces.size(); ++i)
            if (faces[i].distance < faces[best].distance) best = i;
        closest = faces[best];

        SupportVertex s = Support(a, b, closest.normal);
        f32 d = Dot(s.v, closest.normal);
        if (d - closest.distance < 1e-4f) break;  // converged

        // Remove every face the new point can "see" and re-stitch the horizon.
        i32 newIndex = static_cast<i32>(verts.size());
        verts.push_back(s);
        std::vector<std::array<i32, 2>> edges;
        auto addEdge = [&](i32 e0, i32 e1) {
            for (auto it = edges.begin(); it != edges.end(); ++it) {
                if ((*it)[0] == e1 && (*it)[1] == e0) {  // shared edge: cancel
                    edges.erase(it);
                    return;
                }
            }
            edges.push_back({{e0, e1}});
        };
        for (auto it = faces.begin(); it != faces.end();) {
            if (Dot(it->normal, s.v - verts[static_cast<usize>(it->a)].v) > 0.0f) {
                addEdge(it->a, it->b);
                addEdge(it->b, it->c);
                addEdge(it->c, it->a);
                it = faces.erase(it);
            } else {
                ++it;
            }
        }
        for (const auto& e : edges) faces.push_back(MakeFace(verts, e[0], e[1], newIndex));
        if (faces.empty()) break;
    }

    normal = closest.normal;  // points from A toward B (origin -> face direction)
    depth = closest.distance;

    // Recover a contact point: project the origin onto the closest face plane,
    // take barycentric coords there, and blend the witness points on A.
    Vec3 pa = closest.normal * closest.distance;  // closest point on the face to origin
    const SupportVertex& va = verts[static_cast<usize>(closest.a)];
    const SupportVertex& vb = verts[static_cast<usize>(closest.b)];
    const SupportVertex& vc = verts[static_cast<usize>(closest.c)];
    Vec3 v0 = vb.v - va.v, v1 = vc.v - va.v, v2 = pa - va.v;
    f32 d00 = Dot(v0, v0), d01 = Dot(v0, v1), d11 = Dot(v1, v1);
    f32 d20 = Dot(v2, v0), d21 = Dot(v2, v1);
    f32 denom = d00 * d11 - d01 * d01;
    f32 bv = 0.0f, bw = 0.0f;
    if (Abs(denom) > kEpsilon) {
        bv = (d11 * d20 - d01 * d21) / denom;
        bw = (d00 * d21 - d01 * d20) / denom;
    }
    f32 bu = 1.0f - bv - bw;
    Vec3 contactOnA = va.onA * bu + vb.onA * bv + vc.onA * bw;
    // Place the contact midway through the overlap, on the A surface pushed in.
    point = contactOnA - normal * (depth * 0.5f);
    return true;
}

}  // namespace Luma::CRXSH
