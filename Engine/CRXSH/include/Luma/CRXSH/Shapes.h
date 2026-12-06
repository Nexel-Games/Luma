#pragma once

#include <vector>

#include "Luma/CRXSH/LinAlg.h"
#include "Luma/Core/Types.h"
#include "Luma/Math/Geometry.h"

// Collision shapes for the CRXSH physics core. A Collider is expressed in the
// owning body's local frame (optionally offset from the body's center of mass).
// Each shape provides:
//   * a local-space support function (farthest point along a direction), the
//     single primitive GJK/EPA needs, so convex hulls and primitives share one
//     narrowphase path;
//   * a local AABB for the broadphase;
//   * a diagonal inertia tensor for a given mass (shapes are authored so their
//     principal axes align with the local frame).

namespace Luma::CRXSH {

enum class ShapeType : u8 { Sphere, Box, Capsule, Convex };

struct Collider {
    ShapeType type = ShapeType::Box;

    // Box: half extents on each local axis. Sphere/Capsule: `radius`.
    // Capsule: a segment of length 2*halfHeight along local +/-Y, capped by
    // hemispheres of `radius` (total height = 2*(halfHeight+radius)).
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    f32 radius = 0.5f;
    f32 halfHeight = 0.5f;

    // Convex hull vertices in local space (used when type == Convex).
    std::vector<Vec3> points;

    // Offset of the shape origin from the body's center of mass, in the body's
    // local frame (shapes are not independently rotated for now).
    Vec3 localOffset{0.0f, 0.0f, 0.0f};

    // --- Support function (local space, origin at the shape, radius included
    // for rounded shapes) ------------------------------------------------------
    Vec3 SupportLocal(const Vec3& dir) const {
        switch (type) {
            case ShapeType::Sphere:
                return NormalizeOr(dir, Vec3{0, 1, 0}) * radius;
            case ShapeType::Box:
                return {dir.x >= 0.0f ? halfExtents.x : -halfExtents.x,
                        dir.y >= 0.0f ? halfExtents.y : -halfExtents.y,
                        dir.z >= 0.0f ? halfExtents.z : -halfExtents.z};
            case ShapeType::Capsule: {
                Vec3 seg = dir.y >= 0.0f ? Vec3{0, halfHeight, 0} : Vec3{0, -halfHeight, 0};
                return seg + NormalizeOr(dir, Vec3{0, 1, 0}) * radius;
            }
            case ShapeType::Convex: {
                if (points.empty()) return Vec3{0, 0, 0};
                usize best = 0;
                f32 bestDot = Dot(points[0], dir);
                for (usize i = 1; i < points.size(); ++i) {
                    f32 d = Dot(points[i], dir);
                    if (d > bestDot) {
                        bestDot = d;
                        best = i;
                    }
                }
                return points[best];
            }
        }
        return Vec3{0, 0, 0};
    }

    // Local-space AABB (does not include localOffset; callers add it).
    Math::AABB LocalBounds() const {
        Math::AABB b;
        switch (type) {
            case ShapeType::Sphere:
                b.min = Vec3{-radius, -radius, -radius};
                b.max = Vec3{radius, radius, radius};
                break;
            case ShapeType::Box:
                b.min = -halfExtents;
                b.max = halfExtents;
                break;
            case ShapeType::Capsule:
                b.min = Vec3{-radius, -(halfHeight + radius), -radius};
                b.max = Vec3{radius, halfHeight + radius, radius};
                break;
            case ShapeType::Convex: {
                constexpr f32 inf = 1e30f;
                b.min = Vec3{inf, inf, inf};
                b.max = Vec3{-inf, -inf, -inf};
                for (const Vec3& p : points) {
                    b.min = Vec3{Math::Min(b.min.x, p.x), Math::Min(b.min.y, p.y),
                                 Math::Min(b.min.z, p.z)};
                    b.max = Vec3{Math::Max(b.max.x, p.x), Math::Max(b.max.y, p.y),
                                 Math::Max(b.max.z, p.z)};
                }
                if (points.empty()) {
                    b.min = Vec3{0, 0, 0};
                    b.max = Vec3{0, 0, 0};
                }
                break;
            }
        }
        return b;
    }

    // Diagonal inertia tensor (about the center of mass) for a solid shape of
    // the given mass. Principal axes align with the local frame.
    Vec3 InertiaDiagonal(f32 mass) const {
        switch (type) {
            case ShapeType::Sphere: {
                f32 i = 0.4f * mass * radius * radius;  // (2/5) m r^2
                return {i, i, i};
            }
            case ShapeType::Box: {
                f32 x = 2.0f * halfExtents.x, y = 2.0f * halfExtents.y,
                    z = 2.0f * halfExtents.z;
                f32 k = mass / 12.0f;
                return {k * (y * y + z * z), k * (x * x + z * z), k * (x * x + y * y)};
            }
            case ShapeType::Capsule: {
                // Cylinder (height h = 2*halfHeight) + two hemispheres (one
                // sphere) along Y. Standard split-by-volume approximation.
                f32 r = radius, h = 2.0f * halfHeight;
                f32 vCyl = Math::kPi * r * r * h;
                f32 vCap = (4.0f / 3.0f) * Math::kPi * r * r * r;
                f32 total = vCyl + vCap;
                if (total <= 0.0f) return {1, 1, 1};
                f32 mCyl = mass * (vCyl / total);
                f32 mCap = mass * (vCap / total);
                // Axial: half-cylinder + sphere caps.
                f32 iy = 0.5f * mCyl * r * r + 0.4f * mCap * r * r;
                // Perpendicular: cylinder about its diameter + caps shifted to
                // the ends (standard capsule inertia formula).
                f32 ix = mCyl * (h * h / 12.0f + r * r / 4.0f) +
                         mCap * (0.4f * r * r + 0.25f * h * h + 0.375f * h * r);
                return {ix, iy, ix};
            }
            case ShapeType::Convex: {
                // Approximate a convex hull by the inertia of its AABB (a
                // labeled, conservative approximation; exact tensor needs a
                // tetrahedron decomposition).
                Math::AABB b = LocalBounds();
                Vec3 he = b.Extents();
                f32 x = 2.0f * he.x, y = 2.0f * he.y, z = 2.0f * he.z;
                f32 k = mass / 12.0f;
                return {k * (y * y + z * z), k * (x * x + z * z), k * (x * x + y * y)};
            }
        }
        return {1, 1, 1};
    }
};

}  // namespace Luma::CRXSH
