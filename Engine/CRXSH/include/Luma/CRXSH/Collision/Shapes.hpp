#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Collision/CollisionFilter.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <algorithm>
#include <cmath>
#include <variant>
#include <vector>
#include <memory>

namespace Luma::CRXSH::Collision {

enum class ShapeType : uint8_t {
    Sphere = 0,
    Box,
    Plane,
    Capsule,
    Compound,
    Heightfield,
    Convex,
    TriangleMesh
};

struct SphereShape {
    Real radius{0.5f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        return Math::AABB{Math::Vec3{-radius}, Math::Vec3{radius}};
    }
};

struct BoxShape {
    Math::Vec3 halfExtents{0.5f, 0.5f, 0.5f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        return Math::AABB{-halfExtents, halfExtents};
    }
};

struct PlaneShape {
    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
    Real distance{0.0f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        return Math::AABB{Math::Vec3{-10000.0f}, Math::Vec3{10000.0f}};
    }
};

struct CapsuleShape {
    Real radius{0.5f};
    Real halfHeight{0.5f};

    [[nodiscard]] constexpr Math::AABB computeLocalAABB() const noexcept {
        const Real totalHalfY = halfHeight + radius;
        return Math::AABB{
            Math::Vec3{-radius, -totalHalfY, -radius},
            Math::Vec3{radius, totalHalfY, radius}
        };
    }
};

// Regular grid of heights (terrain), static only. Local frame: centred on the
// origin in x / z (x in [-extentX/2, extentX/2]), heights along +y. The
// surface between samples is bilinear, as the engine's terrain samples it.
// Everything below the surface is solid.
struct HeightfieldData {
    uint32_t samplesX{0};
    uint32_t samplesZ{0};
    Real spacingX{1.0f};
    Real spacingZ{1.0f};
    std::vector<Real> heights;  // samplesX * samplesZ, row-major (z * samplesX + x)
    Real minHeight{0.0f};
    Real maxHeight{0.0f};

    [[nodiscard]] bool valid() const noexcept {
        return samplesX >= 2 && samplesZ >= 2 && heights.size() == static_cast<size_t>(samplesX) * samplesZ;
    }
    [[nodiscard]] Real extentX() const noexcept { return static_cast<Real>(samplesX - 1) * spacingX; }
    [[nodiscard]] Real extentZ() const noexcept { return static_cast<Real>(samplesZ - 1) * spacingZ; }
    [[nodiscard]] Real at(uint32_t x, uint32_t z) const noexcept {
        return heights[static_cast<size_t>(z) * samplesX + x];
    }
    void updateBounds() noexcept {
        if (heights.empty()) { minHeight = maxHeight = 0.0f; return; }
        const auto [lo, hi] = std::minmax_element(heights.begin(), heights.end());
        minHeight = *lo;
        maxHeight = *hi;
    }
    // Surface height and (unit) normal at local (x, z); false outside the grid.
    bool sample(Real x, Real z, Real& height, Math::Vec3& normal) const noexcept {
        if (!valid()) return false;
        const Real gx = (x + extentX() * 0.5f) / spacingX;
        const Real gz = (z + extentZ() * 0.5f) / spacingZ;
        const Real maxX = static_cast<Real>(samplesX - 1), maxZ = static_cast<Real>(samplesZ - 1);
        if (!(gx >= 0.0f && gx <= maxX && gz >= 0.0f && gz <= maxZ)) return false;
        const uint32_t x0 = std::min(static_cast<uint32_t>(gx), samplesX - 2);
        const uint32_t z0 = std::min(static_cast<uint32_t>(gz), samplesZ - 2);
        const Real fx = gx - static_cast<Real>(x0), fz = gz - static_cast<Real>(z0);
        const Real h00 = at(x0, z0), h10 = at(x0 + 1, z0), h01 = at(x0, z0 + 1), h11 = at(x0 + 1, z0 + 1);
        height = (h00 * (1.0f - fx) + h10 * fx) * (1.0f - fz) + (h01 * (1.0f - fx) + h11 * fx) * fz;
        const Real dhdx = ((h10 - h00) * (1.0f - fz) + (h11 - h01) * fz) / spacingX;
        const Real dhdz = ((h01 - h00) * (1.0f - fx) + (h11 - h10) * fx) / spacingZ;
        normal = Math::Vec3{-dhdx, 1.0f, -dhdz}.safeNormalize(Math::Vec3::unitY());
        return true;
    }
};

struct HeightfieldShape {
    std::shared_ptr<const HeightfieldData> data;

    [[nodiscard]] Math::AABB computeLocalAABB() const noexcept {
        if (!data || !data->valid()) return Math::AABB{Math::Vec3{0.0f}, Math::Vec3{0.0f}};
        const Real hx = data->extentX() * 0.5f, hz = data->extentZ() * 0.5f;
        // Everything under the surface is solid: extend the box downwards so
        // bodies that tunnel below are still found and pushed back up.
        const Real below = std::max(Real(10.0f), (data->maxHeight - data->minHeight));
        return Math::AABB{Math::Vec3{-hx, data->minHeight - below, -hz}, Math::Vec3{hx, data->maxHeight, hz}};
    }
};

// A convex hull given by its vertices in local space. Collision goes through the
// GJK/EPA path (support = the farthest vertex along a direction). A non-convex
// point set collides as its convex hull. Built from a mesh's vertices, so it
// tracks geometry edits (extrusions, etc.) with no extra sync.
struct ConvexShape {
    std::vector<Math::Vec3> points;

    [[nodiscard]] Math::Vec3 support(const Math::Vec3& dir) const noexcept {
        if (points.empty()) return Math::Vec3{0.0f};
        size_t best = 0;
        Real bestDot = points[0].dot(dir);
        for (size_t i = 1; i < points.size(); ++i) {
            const Real d = points[i].dot(dir);
            if (d > bestDot) { bestDot = d; best = i; }
        }
        return points[best];
    }

    [[nodiscard]] Math::AABB computeLocalAABB() const noexcept {
        if (points.empty()) return Math::AABB{Math::Vec3{0.0f}, Math::Vec3{0.0f}};
        Math::Vec3 lo = points[0], hi = points[0];
        for (const auto& p : points) {
            lo = Math::Vec3{std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = Math::Vec3{std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        return Math::AABB{lo, hi};
    }
};

// Concave triangle soup, static only. Unlike ConvexShape (which collapses a
// mesh to its convex hull), this keeps every triangle, so interiors — rooms,
// bowls, pipes, ramps, stairs modelled as one mesh — collide correctly. A
// bounded-volume hierarchy over the triangles keeps broad queries cheap even
// for large level geometry. Collision is convex-vs-triangles: a moving
// primitive/convex is tested against the triangles its AABB overlaps. Triangle
// meshes never collide against each other or heightfields (both are static), so
// those pairs resolve to no contact.
//
// `vertices`/`indices` are a triangle list in the shape's local frame (entity
// scale baked in at build time, like ConvexShape). Call build() after filling
// them to construct the BVH and bounds.
struct TriangleMeshData {
    std::vector<Math::Vec3> vertices;
    std::vector<uint32_t> indices;  // 3 per triangle, into `vertices`

    struct BvhNode {
        Math::AABB bounds{};
        int32_t left{-1};    // left child index; -1 marks a leaf
        int32_t right{-1};   // right child index; unused for a leaf
        uint32_t start{0};   // leaf: first entry in `order`
        uint32_t count{0};   // leaf: triangle count (0 for internal nodes)
    };
    std::vector<BvhNode> nodes;   // nodes[0] is the root (empty when no triangles)
    std::vector<uint32_t> order;  // triangle ids, grouped by leaf
    Math::AABB bounds{};          // whole-mesh local AABB

    [[nodiscard]] uint32_t triangleCount() const noexcept {
        return static_cast<uint32_t>(indices.size() / 3);
    }
    [[nodiscard]] bool valid() const noexcept {
        return vertices.size() >= 3 && indices.size() >= 3 && (indices.size() % 3) == 0;
    }
    // World/local vertices of triangle `tri` (0-based). No bounds checking.
    void triangle(uint32_t tri, Math::Vec3& a, Math::Vec3& b, Math::Vec3& c) const noexcept {
        const uint32_t i = tri * 3u;
        a = vertices[indices[i]];
        b = vertices[indices[i + 1u]];
        c = vertices[indices[i + 2u]];
    }

    // Builds the BVH and bounds from vertices/indices. Idempotent; a mesh with
    // no usable triangles yields an empty BVH (queries return nothing).
    void build();

    // Appends the ids of every triangle whose AABB overlaps `box` (local space).
    void queryAABB(const Math::AABB& box, std::vector<uint32_t>& outTris) const;

    // Nearest hit of the local-space ray (origin + t*dir, 0 <= t <= maxDist)
    // against the triangles. Returns true with the hit distance and the
    // outward-facing (front) surface normal.
    bool raycastLocal(const Math::Vec3& origin, const Math::Vec3& dir, Real maxDist,
                      Real& outT, Math::Vec3& outNormal) const;
};

struct TriangleMeshShape {
    std::shared_ptr<const TriangleMeshData> data;

    [[nodiscard]] Math::AABB computeLocalAABB() const noexcept {
        if (data && data->valid()) return data->bounds;
        return Math::AABB{Math::Vec3{0.0f}, Math::Vec3{0.0f}};
    }
};

struct CompoundShape;

using ShapeData = std::variant<SphereShape, BoxShape, PlaneShape, CapsuleShape, std::shared_ptr<CompoundShape>,
                               HeightfieldShape, ConvexShape, TriangleMeshShape>;

struct CompoundChild {
    ShapeData shape{SphereShape{0.5f}};
    Math::Transform localTransform{Math::Transform::identity()};
    Real massFraction{1.0f};
};

struct CompoundShape {
    std::vector<CompoundChild> children;

    [[nodiscard]] Math::AABB computeLocalAABB() const noexcept {
        Math::AABB combined;
        for (const auto& child : children) {
            Math::AABB childAABB;
            if (std::holds_alternative<SphereShape>(child.shape)) {
                childAABB = std::get<SphereShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<BoxShape>(child.shape)) {
                childAABB = std::get<BoxShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<PlaneShape>(child.shape)) {
                childAABB = std::get<PlaneShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<CapsuleShape>(child.shape)) {
                childAABB = std::get<CapsuleShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<HeightfieldShape>(child.shape)) {
                childAABB = std::get<HeightfieldShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<ConvexShape>(child.shape)) {
                childAABB = std::get<ConvexShape>(child.shape).computeLocalAABB();
            } else if (std::holds_alternative<TriangleMeshShape>(child.shape)) {
                childAABB = std::get<TriangleMeshShape>(child.shape).computeLocalAABB();
            }
            combined.encapsulate(childAABB.transformed(child.localTransform));
        }
        return combined;
    }
};

struct ColliderDesc {
    ShapeData shape{SphereShape{0.5f}};
    Math::Transform localTransform{Math::Transform::identity()};
    CollisionFilter filter{};
    Real friction{0.5f};
    Real restitution{0.0f};

    [[nodiscard]] ShapeType getType() const noexcept {
        return static_cast<ShapeType>(shape.index());
    }

    [[nodiscard]] Math::AABB computeWorldAABB(const Math::Transform& worldTransform) const noexcept {
        const Math::Transform combined = worldTransform * localTransform;
        Math::AABB localAABB;
        if (std::holds_alternative<SphereShape>(shape)) {
            localAABB = std::get<SphereShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<BoxShape>(shape)) {
            localAABB = std::get<BoxShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<PlaneShape>(shape)) {
            localAABB = std::get<PlaneShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<CapsuleShape>(shape)) {
            localAABB = std::get<CapsuleShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<std::shared_ptr<CompoundShape>>(shape)) {
            const auto& comp = std::get<std::shared_ptr<CompoundShape>>(shape);
            if (comp) {
                localAABB = comp->computeLocalAABB();
            }
        } else if (std::holds_alternative<HeightfieldShape>(shape)) {
            localAABB = std::get<HeightfieldShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<ConvexShape>(shape)) {
            localAABB = std::get<ConvexShape>(shape).computeLocalAABB();
        } else if (std::holds_alternative<TriangleMeshShape>(shape)) {
            localAABB = std::get<TriangleMeshShape>(shape).computeLocalAABB();
        }
        return localAABB.transformed(combined);
    }
};

} // namespace Luma::CRXSH::Collision
