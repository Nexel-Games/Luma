#pragma once

#include <cmath>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Math/Quat.h"

// Linear algebra used by the CRXSH physics core. The solver works in f32 world
// space and reuses the engine's Vec3/Quat/Mat4, adding the operators the core
// math module leaves out (component products, unary negate, a 3x3 matrix for
// inertia tensors). Everything here is engine-agnostic: it depends only on
// Luma::Math and never on the scene/ECS, so the solver stays reusable.

namespace Luma::CRXSH {

using Math::Mat4;
using Math::Quat;
using Math::Vec3;
using Math::Cross;
using Math::Dot;

inline Vec3 operator-(const Vec3& v) { return {-v.x, -v.y, -v.z}; }
inline Vec3 Mul(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

inline f32 LengthSq(const Vec3& v) { return Dot(v, v); }
// Length comes from Luma::Math (found via ADL on Vec3); do not redefine it here.
using Math::Length;

// Safe normalize: returns `fallback` when `v` is shorter than `eps`.
inline Vec3 NormalizeOr(const Vec3& v, const Vec3& fallback, f32 eps = 1e-8f) {
    f32 len2 = Dot(v, v);
    if (len2 < eps * eps) return fallback;
    return v * (1.0f / std::sqrt(len2));
}

inline f32 Abs(f32 v) { return v < 0.0f ? -v : v; }

// Builds an arbitrary orthonormal basis whose first axis is `n` (assumed unit).
// Used to pick two friction tangents for a contact normal.
inline void OrthonormalBasis(const Vec3& n, Vec3& t1, Vec3& t2) {
    // Choose the reference axis least aligned with n to avoid degeneracy.
    if (Abs(n.x) >= Abs(n.y) && Abs(n.x) >= Abs(n.z)) {
        t1 = NormalizeOr(Vec3{-n.y, n.x, 0.0f}, Vec3{0, 1, 0});
    } else {
        t1 = NormalizeOr(Vec3{0.0f, -n.z, n.y}, Vec3{1, 0, 0});
    }
    t2 = Cross(n, t1);
}

// Column-major 3x3 matrix: element (row r, col c) at m[c*3 + r]. Used for
// rotation and (inverse) inertia tensors in world space.
struct Mat3 {
    f32 m[9] = {0};

    static Mat3 Zero() { return Mat3{}; }
    static Mat3 Identity() {
        Mat3 r;
        r.m[0] = r.m[4] = r.m[8] = 1.0f;
        return r;
    }
    // Diagonal matrix from a vector.
    static Mat3 Diagonal(const Vec3& d) {
        Mat3 r;
        r.m[0] = d.x;
        r.m[4] = d.y;
        r.m[8] = d.z;
        return r;
    }
    // Rotation matrix from a unit quaternion.
    static Mat3 FromQuat(const Quat& q) {
        f32 xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        f32 xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        f32 wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
        Mat3 r;
        r.m[0] = 1.0f - 2.0f * (yy + zz);
        r.m[1] = 2.0f * (xy + wz);
        r.m[2] = 2.0f * (xz - wy);
        r.m[3] = 2.0f * (xy - wz);
        r.m[4] = 1.0f - 2.0f * (xx + zz);
        r.m[5] = 2.0f * (yz + wx);
        r.m[6] = 2.0f * (xz + wy);
        r.m[7] = 2.0f * (yz - wx);
        r.m[8] = 1.0f - 2.0f * (xx + yy);
        return r;
    }

    Vec3 operator*(const Vec3& v) const {
        return {m[0] * v.x + m[3] * v.y + m[6] * v.z,
                m[1] * v.x + m[4] * v.y + m[7] * v.z,
                m[2] * v.x + m[5] * v.y + m[8] * v.z};
    }
    Mat3 operator*(const Mat3& b) const {
        Mat3 r;
        for (int c = 0; c < 3; ++c) {
            for (int row = 0; row < 3; ++row) {
                f32 s = 0.0f;
                for (int k = 0; k < 3; ++k) s += m[k * 3 + row] * b.m[c * 3 + k];
                r.m[c * 3 + row] = s;
            }
        }
        return r;
    }
    Mat3 Transposed() const {
        Mat3 r;
        for (int c = 0; c < 3; ++c)
            for (int row = 0; row < 3; ++row) r.m[c * 3 + row] = m[row * 3 + c];
        return r;
    }
};

// Integrates a unit orientation quaternion by a world-space angular velocity
// `w` (rad/s) over `dt`, then renormalizes. dq/dt = 0.5 * (w,0) * q.
inline Quat IntegrateOrientation(const Quat& q, const Vec3& w, f32 dt) {
    Quat wq{w.x, w.y, w.z, 0.0f};
    Quat dq = wq * q;  // Hamilton product (w,0) * q
    Quat r{q.x + dq.x * 0.5f * dt, q.y + dq.y * 0.5f * dt, q.z + dq.z * 0.5f * dt,
           q.w + dq.w * 0.5f * dt};
    return Math::Normalize(r);
}

}  // namespace Luma::CRXSH
