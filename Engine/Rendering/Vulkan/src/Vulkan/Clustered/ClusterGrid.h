#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::Clustered {

// Froxel light-grid math (renderer-internal; pure, GPU-free, unit-tested).
// The clustered culling compute shaders (cluster_build.comp / light_cull.comp)
// mirror these functions in GLSL. View space is -Z forward (the engine's
// Math::Perspective convention): cluster AABB z values are negative, with the
// near face at the larger (less negative) z.

struct ClusterDims {
    u32 x = 16;
    u32 y = 9;
    u32 z = 24;
};

struct ClusterAABB {
    Math::Vec3 minV;
    Math::Vec3 maxV;
};

// Total clusters in the grid.
u32 ClusterCount(ClusterDims dims);

// Flatten a 3D cluster coordinate to a linear index (x fastest, then y, then z).
u32 ClusterIndex(ClusterDims dims, u32 cx, u32 cy, u32 cz);

// Positive view-space depth at the near face of slice `slice`
// (exponential slicing): nearZ * (farZ/nearZ)^(slice/slicesZ).
f32 SliceViewDepth(u32 slice, f32 nearZ, f32 farZ, u32 slicesZ);

// Z-slice containing a positive view-space depth `viewZ`
// (inverse of SliceViewDepth), clamped to [0, slicesZ-1].
u32 SliceFromViewZ(f32 viewZ, f32 nearZ, f32 farZ, u32 slicesZ);

// View-space AABB of cluster (cx,cy,cz): unproject the froxel's screen-tile
// corners through `invProj` and intersect with the slice's near/far depth planes.
ClusterAABB ComputeClusterAABB(ClusterDims dims, u32 cx, u32 cy, u32 cz,
                               const Math::Mat4& invProj, f32 nearZ, f32 farZ,
                               u32 screenW, u32 screenH);

// Sphere vs. axis-aligned box (closest-point test).
bool SphereIntersectsAABB(const Math::Vec3& center, f32 radius, const ClusterAABB& box);

}  // namespace Luma::Clustered
