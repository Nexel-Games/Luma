#include "Luma/ProMesh/Picking.h"

#include <algorithm>
#include <cmath>

namespace Luma::ProMesh {
namespace {

using Math::Mat4;
using Math::Vec3;

Vec3 Add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 Mul(const Vec3& a, f32 s) { return {a.x * s, a.y * s, a.z * s}; }

Vec3 TransformPoint(const Mat4& m, const Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

Vec3 TransformDirection(const Mat4& m, const Vec3& d) {
    return {m.m[0] * d.x + m.m[4] * d.y + m.m[8] * d.z,
            m.m[1] * d.x + m.m[5] * d.y + m.m[9] * d.z,
            m.m[2] * d.x + m.m[6] * d.y + m.m[10] * d.z};
}

// Normals transform by the inverse transpose (transpose of `inverse`).
Vec3 TransformNormal(const Mat4& inverse, const Vec3& n) {
    return {inverse.m[0] * n.x + inverse.m[1] * n.y + inverse.m[2] * n.z,
            inverse.m[4] * n.x + inverse.m[5] * n.y + inverse.m[6] * n.z,
            inverse.m[8] * n.x + inverse.m[9] * n.y + inverse.m[10] * n.z};
}

bool RayTriangle(const Vec3& origin, const Vec3& direction, const Vec3& a, const Vec3& b,
                 const Vec3& c, f32& t) {
    const Vec3 e1 = Sub(b, a);
    const Vec3 e2 = Sub(c, a);
    const Vec3 p = Cross(direction, e2);
    const f32 det = Dot(e1, p);
    if (std::fabs(det) < 1.0e-12f) return false;
    const f32 inv = 1.0f / det;
    const Vec3 s = Sub(origin, a);
    const f32 u = Dot(s, p) * inv;
    if (u < 0.0f || u > 1.0f) return false;
    const Vec3 q = Cross(s, e1);
    const f32 v = Dot(direction, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return false;
    const f32 hit = Dot(e2, q) * inv;
    if (hit <= 1.0e-6f) return false;
    t = hit;
    return true;
}

// Closest point on triangle (Ericson, Real-Time Collision Detection).
Vec3 ClosestOnTriangle(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 ab = Sub(b, a);
    const Vec3 ac = Sub(c, a);
    const Vec3 ap = Sub(p, a);
    const f32 d1 = Dot(ab, ap);
    const f32 d2 = Dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;

    const Vec3 bp = Sub(p, b);
    const f32 d3 = Dot(ab, bp);
    const f32 d4 = Dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;

    const f32 vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        const f32 v = d1 / (d1 - d3);
        return Add(a, Mul(ab, v));
    }

    const Vec3 cp = Sub(p, c);
    const f32 d5 = Dot(ab, cp);
    const f32 d6 = Dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;

    const f32 vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        const f32 w = d2 / (d2 - d6);
        return Add(a, Mul(ac, w));
    }

    const f32 va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const f32 w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return Add(b, Mul(Sub(c, b), w));
    }

    const f32 denom = 1.0f / (va + vb + vc);
    const f32 v = vb * denom;
    const f32 w = vc * denom;
    return Add(a, Add(Mul(ab, v), Mul(ac, w)));
}

}  // namespace

bool RaycastMesh(const EditableMesh& mesh, const Mat4& model, const Vec3& origin,
                 const Vec3& direction, MeshRayHit& out) {
    out = MeshRayHit{};
    if (mesh.faces.empty()) return false;
    const Mat4 inverse = Math::Inverse(model);
    const Vec3 localOrigin = TransformPoint(inverse, origin);
    Vec3 localDirection = TransformDirection(inverse, direction);
    const f32 length = std::sqrt(Dot(localDirection, localDirection));
    if (length < 1.0e-12f) return false;
    localDirection = Mul(localDirection, 1.0f / length);

    f32 best = 1.0e30f;
    u32 bestFace = kInvalid;
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        const MeshFace& face = mesh.faces[f];
        for (usize i = 1; i + 1 < face.vertices.size(); ++i) {
            const Vec3& a = mesh.positions[face.vertices[0]];
            const Vec3& b = mesh.positions[face.vertices[i]];
            const Vec3& c = mesh.positions[face.vertices[i + 1]];
            f32 t = 0.0f;
            if (RayTriangle(localOrigin, localDirection, a, b, c, t) && t < best) {
                best = t;
                bestFace = f;
            }
        }
    }
    if (bestFace == kInvalid) return false;
    const Vec3 localPoint = Add(localOrigin, Mul(localDirection, best));
    out.hit = true;
    out.point = TransformPoint(model, localPoint);
    out.t = Dot(Sub(out.point, origin), direction);
    out.face = bestFace;
    const Vec3 localNormal = mesh.FaceNormal(bestFace);
    out.normal = Normalize(TransformNormal(inverse, localNormal));
    return true;
}

bool ClosestPointOnMesh(const EditableMesh& mesh, const Mat4& model, const Vec3& point,
                        Vec3& outPoint, Vec3& outNormal, u32* outFace) {
    if (mesh.faces.empty()) return false;
    const Mat4 inverse = Math::Inverse(model);
    const Vec3 local = TransformPoint(inverse, point);
    f32 best = 1.0e30f;
    Vec3 bestPoint{0.0f, 0.0f, 0.0f};
    u32 bestFace = kInvalid;
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        const MeshFace& face = mesh.faces[f];
        for (usize i = 1; i + 1 < face.vertices.size(); ++i) {
            const Vec3& a = mesh.positions[face.vertices[0]];
            const Vec3& b = mesh.positions[face.vertices[i]];
            const Vec3& c = mesh.positions[face.vertices[i + 1]];
            const Vec3 closest = ClosestOnTriangle(local, a, b, c);
            const Vec3 delta = Sub(local, closest);
            const f32 distance = Dot(delta, delta);
            if (distance < best) {
                best = distance;
                bestPoint = closest;
                bestFace = f;
            }
        }
    }
    if (bestFace == kInvalid) return false;
    outPoint = TransformPoint(model, bestPoint);
    outNormal = Normalize(TransformNormal(inverse, mesh.FaceNormal(bestFace)));
    if (outFace) *outFace = bestFace;
    return true;
}

}  // namespace Luma::ProMesh
