#include "Vulkan/Clustered/ClusterGrid.h"

#include <algorithm>
#include <cmath>

namespace Luma::Clustered {

namespace {
// Multiply a column-major Mat4 by a Vec4.
Math::Vec4 Mul(const Math::Mat4& m, const Math::Vec4& v) {
    return {
        m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z + m.m[12] * v.w,
        m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z + m.m[13] * v.w,
        m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * v.w,
        m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * v.w,
    };
}

// View-space ray direction (from the eye at the origin) through a tile corner
// given in NDC xy, by unprojecting a point on the far plane (NDC z = 1).
Math::Vec3 UnprojectDir(const Math::Mat4& invProj, f32 ndcX, f32 ndcY) {
    Math::Vec4 p = Mul(invProj, Math::Vec4(ndcX, ndcY, 1.0f, 1.0f));
    f32 inv = p.w != 0.0f ? 1.0f / p.w : 0.0f;
    return {p.x * inv, p.y * inv, p.z * inv};
}
}  // namespace

u32 ClusterCount(ClusterDims dims) { return dims.x * dims.y * dims.z; }

u32 ClusterIndex(ClusterDims dims, u32 cx, u32 cy, u32 cz) {
    return cx + dims.x * (cy + dims.y * cz);
}

f32 SliceViewDepth(u32 slice, f32 nearZ, f32 farZ, u32 slicesZ) {
    if (slicesZ == 0) return nearZ;
    f32 t = static_cast<f32>(slice) / static_cast<f32>(slicesZ);
    return nearZ * std::pow(farZ / nearZ, t);
}

u32 SliceFromViewZ(f32 viewZ, f32 nearZ, f32 farZ, u32 slicesZ) {
    if (slicesZ == 0) return 0;
    f32 z = std::max(viewZ, nearZ);
    f32 s = std::log(z / nearZ) / std::log(farZ / nearZ) * static_cast<f32>(slicesZ);
    i32 slice = static_cast<i32>(std::floor(s));
    slice = std::clamp(slice, 0, static_cast<i32>(slicesZ) - 1);
    return static_cast<u32>(slice);
}

ClusterAABB ComputeClusterAABB(ClusterDims dims, u32 cx, u32 cy, u32 cz,
                               const Math::Mat4& invProj, f32 nearZ, f32 farZ,
                               u32 /*screenW*/, u32 /*screenH*/) {
    // NDC tile bounds for this froxel column.
    f32 x0 = static_cast<f32>(cx) / dims.x * 2.0f - 1.0f;
    f32 x1 = static_cast<f32>(cx + 1) / dims.x * 2.0f - 1.0f;
    f32 y0 = static_cast<f32>(cy) / dims.y * 2.0f - 1.0f;
    f32 y1 = static_cast<f32>(cy + 1) / dims.y * 2.0f - 1.0f;

    // Positive view-space depths at the near/far faces of this slice.
    f32 zNear = SliceViewDepth(cz, nearZ, farZ, dims.z);
    f32 zFar = SliceViewDepth(cz + 1, nearZ, farZ, dims.z);

    const Math::Vec3 corners[4] = {
        UnprojectDir(invProj, x0, y0), UnprojectDir(invProj, x1, y0),
        UnprojectDir(invProj, x0, y1), UnprojectDir(invProj, x1, y1)};

    f32 big = 3.0e38f;
    Math::Vec3 mn(big, big, big);
    Math::Vec3 mx(-big, -big, -big);
    const f32 depths[2] = {zNear, zFar};
    for (const Math::Vec3& dir : corners) {
        for (f32 d : depths) {
            // View space is -Z forward: the plane is view-z == -d.
            f32 t = dir.z != 0.0f ? (-d) / dir.z : 0.0f;
            Math::Vec3 pt = dir * t;
            mn.x = std::min(mn.x, pt.x);
            mn.y = std::min(mn.y, pt.y);
            mn.z = std::min(mn.z, pt.z);
            mx.x = std::max(mx.x, pt.x);
            mx.y = std::max(mx.y, pt.y);
            mx.z = std::max(mx.z, pt.z);
        }
    }
    return {mn, mx};
}

bool SphereIntersectsAABB(const Math::Vec3& center, f32 radius, const ClusterAABB& box) {
    f32 sqDist = 0.0f;
    const f32 c[3] = {center.x, center.y, center.z};
    const f32 mn[3] = {box.minV.x, box.minV.y, box.minV.z};
    const f32 mx[3] = {box.maxV.x, box.maxV.y, box.maxV.z};
    for (int i = 0; i < 3; ++i) {
        f32 v = c[i];
        if (v < mn[i]) sqDist += (mn[i] - v) * (mn[i] - v);
        if (v > mx[i]) sqDist += (v - mx[i]) * (v - mx[i]);
    }
    return sqDist <= radius * radius;
}

}  // namespace Luma::Clustered
