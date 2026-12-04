#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <set>

#include "Luma/Math/Math.h"
#include "Vulkan/Clustered/ClusterGrid.h"

using namespace Luma;
using namespace Luma::Clustered;
using Catch::Approx;

namespace {
constexpr f32 kNear = 0.1f;
constexpr f32 kFar = 100.0f;
}  // namespace

TEST_CASE("SliceFromViewZ maps the near/far depths to the end slices", "[rendering][lighting]") {
    const u32 slices = 24;
    CHECK(SliceFromViewZ(kNear, kNear, kFar, slices) == 0u);
    CHECK(SliceFromViewZ(kFar, kNear, kFar, slices) == slices - 1);
    // Below near / above far clamp to the ends.
    CHECK(SliceFromViewZ(0.01f, kNear, kFar, slices) == 0u);
    CHECK(SliceFromViewZ(1000.0f, kNear, kFar, slices) == slices - 1);
}

TEST_CASE("SliceFromViewZ is monotonic non-decreasing across the range", "[rendering][lighting]") {
    const u32 slices = 24;
    u32 prev = 0;
    for (int i = 0; i <= 200; ++i) {
        f32 z = kNear + (kFar - kNear) * (static_cast<f32>(i) / 200.0f);
        u32 s = SliceFromViewZ(z, kNear, kFar, slices);
        CHECK(s >= prev);
        CHECK(s < slices);
        prev = s;
    }
}

TEST_CASE("ClusterIndex is a bijection over the grid", "[rendering][lighting]") {
    ClusterDims d{16, 9, 24};
    const u32 count = ClusterCount(d);
    CHECK(count == 16u * 9u * 24u);
    std::set<u32> seen;
    for (u32 z = 0; z < d.z; ++z)
        for (u32 y = 0; y < d.y; ++y)
            for (u32 x = 0; x < d.x; ++x) {
                u32 idx = ClusterIndex(d, x, y, z);
                CHECK(idx < count);
                CHECK(seen.insert(idx).second);  // no collisions
            }
    CHECK(seen.size() == count);
}

TEST_CASE("SphereIntersectsAABB detects hits and misses", "[rendering][lighting]") {
    ClusterAABB box{Math::Vec3(-1, -1, -1), Math::Vec3(1, 1, 1)};
    // Center inside.
    CHECK(SphereIntersectsAABB(Math::Vec3(0, 0, 0), 0.1f, box));
    // Just touching the +x face.
    CHECK(SphereIntersectsAABB(Math::Vec3(1.5f, 0, 0), 0.5f, box));
    // 2*radius beyond the +x face: miss.
    CHECK_FALSE(SphereIntersectsAABB(Math::Vec3(2.01f, 0, 0), 1.0f, box));
}

TEST_CASE("ComputeClusterAABB Z slices are contiguous and start at -near",
          "[rendering][lighting]") {
    ClusterDims d{16, 9, 24};
    Math::Mat4 proj = Math::Perspective(Math::Radians(60.0f), 16.0f / 9.0f, kNear, kFar);
    Math::Mat4 invProj = Math::Inverse(proj);

    // Nearest slice's near face sits at view z == -near (view space is -Z forward).
    ClusterAABB s0 = ComputeClusterAABB(d, 8, 4, 0, invProj, kNear, kFar, 1920, 1080);
    CHECK(s0.maxV.z == Approx(-kNear).margin(1e-3));

    // Adjacent slices meet: the far face of slice k equals the near face of slice k+1.
    for (u32 k = 0; k + 1 < d.z; ++k) {
        ClusterAABB a = ComputeClusterAABB(d, 8, 4, k, invProj, kNear, kFar, 1920, 1080);
        ClusterAABB b = ComputeClusterAABB(d, 8, 4, k + 1, invProj, kNear, kFar, 1920, 1080);
        CHECK(a.minV.z == Approx(b.maxV.z).margin(1e-2));
        CHECK(a.minV.z < a.maxV.z);  // min is the farther (more negative) face
    }
}
