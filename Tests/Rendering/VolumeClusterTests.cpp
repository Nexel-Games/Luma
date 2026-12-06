#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "Vulkan/LumeX/VolumeClusters.h"

using namespace Luma;

namespace {
struct Cloud {
    std::vector<Math::Vec3> centers;
    std::vector<Math::Vec3> extents;
    void AddBlob(const Math::Vec3& at, int n, f32 spread, f32 radius) {
        for (int i = 0; i < n; ++i) {
            const f32 t = static_cast<f32>(i) / static_cast<f32>(n);
            centers.push_back({at.x + spread * (t - 0.5f), at.y + spread * t, at.z - spread * (t - 0.5f)});
            extents.push_back({radius, radius, radius});
        }
    }
    std::vector<VolumeCluster> Build(u32 maxClusters) const {
        return BuildVolumeClusters(centers.data(), extents.data(), static_cast<u32>(centers.size()),
                                   maxClusters, 2.0f);
    }
};
}  // namespace

TEST_CASE("Separate volumetric effects get separate volumes", "[rendering][lumex]") {
    Cloud cloud;
    cloud.AddBlob({0.0f, 0.0f, 0.0f}, 40, 1.5f, 0.5f);   // campfire
    cloud.AddBlob({0.0f, 0.0f, 8.0f}, 60, 4.0f, 0.8f);   // tornado 8 m away
    const auto clusters = cloud.Build(4);
    REQUIRE(clusters.size() == 2);
    CHECK(clusters[0].particles.size() == 40);
    CHECK(clusters[1].particles.size() == 60);
    // Each grid now only spans its own effect, not the 8 m gap between them.
    for (const auto& c : clusters) CHECK(c.boundsMax.z - c.boundsMin.z < 6.0f);
}

TEST_CASE("Overlapping volumes merge and the volume budget is respected", "[rendering][lumex]") {
    Cloud overlapping;
    overlapping.AddBlob({0.0f, 0.0f, 0.0f}, 10, 0.5f, 2.5f);
    overlapping.AddBlob({4.5f, 0.0f, 0.0f}, 10, 0.5f, 2.5f);  // bounds overlap: one volume
    CHECK(overlapping.Build(4).size() == 1);

    Cloud many;
    for (int i = 0; i < 6; ++i) many.AddBlob({static_cast<f32>(i) * 20.0f, 0.0f, 0.0f}, 5, 0.5f, 0.3f);
    const auto clusters = many.Build(4);
    REQUIRE(clusters.size() == 4);
    usize total = 0;
    for (const auto& c : clusters) total += c.particles.size();
    CHECK(total == 30);  // every particle is rendered by exactly one volume
}

TEST_CASE("Volume clustering handles empty input", "[rendering][lumex]") {
    CHECK(BuildVolumeClusters(nullptr, nullptr, 0, 4, 2.0f).empty());
}
