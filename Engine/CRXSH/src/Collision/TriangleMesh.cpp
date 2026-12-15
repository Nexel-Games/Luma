#include <Luma/CRXSH/Collision/Shapes.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

// Triangle-mesh (concave) collision geometry: BVH construction, AABB overlap
// queries and ray intersection. The narrowphase (Narrowphase.cpp) and the
// raycaster (Raycast.cpp) consume these. Everything here is in the shape's
// local frame; callers bake the body transform in.

namespace Luma::CRXSH::Collision {

namespace {

constexpr uint32_t kLeafSize = 4;  // triangles per BVH leaf

Math::AABB triBounds(const Math::Vec3& a, const Math::Vec3& b, const Math::Vec3& c) noexcept {
    Math::AABB box;
    box.encapsulate(a);
    box.encapsulate(b);
    box.encapsulate(c);
    return box;
}

// Slab test: does the ray (origin + t*dir, 0 <= t <= limit) reach `box`?
// Handles axis-parallel rays (a zero direction component) explicitly.
bool rayHitsAABB(const Math::AABB& box, const Math::Vec3& o, const Math::Vec3& d, Real limit) noexcept {
    Real tmin = 0.0f;
    Real tmax = limit;
    const Real oc[3] = {o.x, o.y, o.z};
    const Real dc[3] = {d.x, d.y, d.z};
    const Real lo[3] = {box.min.x, box.min.y, box.min.z};
    const Real hi[3] = {box.max.x, box.max.y, box.max.z};
    constexpr Real kEps = 1e-9f;
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(dc[a]) < kEps) {
            if (oc[a] < lo[a] || oc[a] > hi[a]) return false;  // parallel & outside
            continue;
        }
        const Real inv = Real(1) / dc[a];
        Real t1 = (lo[a] - oc[a]) * inv;
        Real t2 = (hi[a] - oc[a]) * inv;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    return true;
}

// Moller-Trumbore. Returns true with the hit distance `t` (>= 0) when the ray
// crosses the triangle within `maxT`. Double-sided.
bool rayTriangle(const Math::Vec3& o, const Math::Vec3& d, const Math::Vec3& a, const Math::Vec3& b,
                 const Math::Vec3& c, Real maxT, Real& outT) noexcept {
    constexpr Real kEps = 1e-8f;
    const Math::Vec3 e1 = b - a;
    const Math::Vec3 e2 = c - a;
    const Math::Vec3 p = d.cross(e2);
    const Real det = e1.dot(p);
    if (std::fabs(det) < kEps) return false;  // parallel to the triangle plane
    const Real invDet = Real(1) / det;
    const Math::Vec3 tvec = o - a;
    const Real u = tvec.dot(p) * invDet;
    if (u < 0.0f || u > 1.0f) return false;
    const Math::Vec3 q = tvec.cross(e1);
    const Real v = d.dot(q) * invDet;
    if (v < 0.0f || (u + v) > 1.0f) return false;
    const Real t = e2.dot(q) * invDet;
    if (t < 0.0f || t > maxT) return false;
    outT = t;
    return true;
}

}  // namespace

void TriangleMeshData::build() {
    nodes.clear();
    order.clear();
    bounds = Math::AABB{};
    if (!valid()) return;

    const uint32_t triCount = triangleCount();
    std::vector<Math::AABB> bb(triCount);
    std::vector<Math::Vec3> centroid(triCount);
    order.resize(triCount);
    for (uint32_t t = 0; t < triCount; ++t) {
        Math::Vec3 a, b, c;
        triangle(t, a, b, c);
        bb[t] = triBounds(a, b, c);
        centroid[t] = (a + b + c) * (Real(1) / Real(3));
        order[t] = t;
        bounds.encapsulate(bb[t]);
    }

    nodes.reserve(static_cast<size_t>(triCount) * 2u + 1u);
    nodes.push_back(BvhNode{});  // root placeholder (filled below)

    struct Range {
        uint32_t start;
        uint32_t end;
        int32_t node;
    };
    std::vector<Range> stack;
    stack.push_back({0u, triCount, 0});

    while (!stack.empty()) {
        const Range r = stack.back();
        stack.pop_back();

        Math::AABB nodeBounds;
        Math::AABB centroidBounds;
        for (uint32_t i = r.start; i < r.end; ++i) {
            nodeBounds.encapsulate(bb[order[i]]);
            centroidBounds.encapsulate(centroid[order[i]]);
        }

        BvhNode node{};
        node.bounds = nodeBounds;
        const uint32_t count = r.end - r.start;

        auto makeLeaf = [&]() {
            node.left = -1;
            node.right = -1;
            node.start = r.start;
            node.count = count;
            nodes[static_cast<size_t>(r.node)] = node;
        };

        if (count <= kLeafSize) {
            makeLeaf();
            continue;
        }

        const Math::Vec3 ext = centroidBounds.extents();
        int axis = 0;
        if (ext.y >= ext.x && ext.y >= ext.z) axis = 1;
        else if (ext.z >= ext.x && ext.z >= ext.y) axis = 2;
        auto axisVal = [axis](const Math::Vec3& v) { return axis == 0 ? v.x : (axis == 1 ? v.y : v.z); };

        const uint32_t mid = r.start + count / 2u;
        std::nth_element(order.begin() + r.start, order.begin() + mid, order.begin() + r.end,
                         [&](uint32_t l, uint32_t rr) { return axisVal(centroid[l]) < axisVal(centroid[rr]); });

        if (mid <= r.start || mid >= r.end) {
            // Coincident centroids: cannot split, keep as a (larger) leaf.
            makeLeaf();
            continue;
        }

        const int32_t leftIdx = static_cast<int32_t>(nodes.size());
        nodes.push_back(BvhNode{});
        const int32_t rightIdx = static_cast<int32_t>(nodes.size());
        nodes.push_back(BvhNode{});
        node.left = leftIdx;
        node.right = rightIdx;
        node.start = 0;
        node.count = 0;
        nodes[static_cast<size_t>(r.node)] = node;

        stack.push_back({r.start, mid, leftIdx});
        stack.push_back({mid, r.end, rightIdx});
    }
}

void TriangleMeshData::queryAABB(const Math::AABB& box, std::vector<uint32_t>& outTris) const {
    if (nodes.empty() || !box.isValid()) return;
    std::vector<int32_t> stack;
    stack.push_back(0);
    while (!stack.empty()) {
        const int32_t ni = stack.back();
        stack.pop_back();
        const BvhNode& n = nodes[static_cast<size_t>(ni)];
        if (!n.bounds.intersects(box)) continue;
        if (n.left < 0) {
            for (uint32_t i = 0; i < n.count; ++i) {
                const uint32_t tri = order[n.start + i];
                Math::Vec3 a, b, c;
                triangle(tri, a, b, c);
                if (triBounds(a, b, c).intersects(box)) outTris.push_back(tri);
            }
        } else {
            stack.push_back(n.left);
            stack.push_back(n.right);
        }
    }
}

bool TriangleMeshData::raycastLocal(const Math::Vec3& origin, const Math::Vec3& dir, Real maxDist, Real& outT,
                                    Math::Vec3& outNormal) const {
    if (nodes.empty()) return false;
    const Math::Vec3 d = dir.safeNormalize(Math::Vec3{0.0f, 0.0f, 1.0f});

    Real bestT = maxDist;
    bool hit = false;
    Math::Vec3 bestNormal{Math::Vec3::unitY()};

    std::vector<int32_t> stack;
    stack.push_back(0);
    while (!stack.empty()) {
        const int32_t ni = stack.back();
        stack.pop_back();
        const BvhNode& n = nodes[static_cast<size_t>(ni)];
        if (!rayHitsAABB(n.bounds, origin, d, bestT)) continue;
        if (n.left < 0) {
            for (uint32_t i = 0; i < n.count; ++i) {
                const uint32_t tri = order[n.start + i];
                Math::Vec3 a, b, c;
                triangle(tri, a, b, c);
                Real t = 0.0f;
                if (rayTriangle(origin, d, a, b, c, bestT, t) && t < bestT) {
                    bestT = t;
                    Math::Vec3 nrm = (b - a).cross(c - a).safeNormalize(Math::Vec3::unitY());
                    if (nrm.dot(d) > 0.0f) nrm = -nrm;  // face the ray origin
                    bestNormal = nrm;
                    hit = true;
                }
            }
        } else {
            stack.push_back(n.left);
            stack.push_back(n.right);
        }
    }

    if (hit) {
        outT = bestT;
        outNormal = bestNormal;
    }
    return hit;
}

}  // namespace Luma::CRXSH::Collision
