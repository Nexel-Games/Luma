// Clustered-lighting quality tiers: tier presets -> RenderQuality, settings
// round-trip of the new fields, and GPU-limit negotiation.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "Luma/Graphics/GraphicsSettings.h"
#include "Vulkan/Clustered/QualityNegotiation.h"

using namespace Luma;
using Graphics::QualityTier;
using Graphics::RenderingSettings;

TEST_CASE("Each quality tier maps to its documented clustered-lighting settings",
          "[rendering][lighting]") {
    struct Expect {
        QualityTier tier;
        u32 cx, cy, cz, maxLights, perCluster;
        bool ltc;
    };
    const Expect table[] = {
        {QualityTier::Low, 12, 7, 16, 1024, 128, false},
        {QualityTier::Medium, 16, 9, 16, 2048, 192, true},
        {QualityTier::High, 16, 9, 24, 4096, 256, true},
        {QualityTier::Epic, 24, 12, 32, 8192, 512, true},
    };
    for (const Expect& e : table) {
        Renderer2::RenderQuality q = Graphics::ToRenderQuality(Graphics::TierPreset(e.tier));
        CHECK(q.clusterX == e.cx);
        CHECK(q.clusterY == e.cy);
        CHECK(q.clusterZ == e.cz);
        CHECK(q.maxSceneLights == e.maxLights);
        CHECK(q.maxLightsPerCluster == e.perCluster);
        CHECK(q.ltcAreaLights == e.ltc);
    }
}

TEST_CASE("Clustered-lighting fields round-trip through rendering settings",
          "[rendering][lighting]") {
    RenderingSettings s = Graphics::TierPreset(QualityTier::Epic);
    RenderingSettings loaded = Graphics::LoadRendering(Graphics::SaveRendering(s));
    CHECK(loaded.clusterX == s.clusterX);
    CHECK(loaded.clusterY == s.clusterY);
    CHECK(loaded.clusterZ == s.clusterZ);
    CHECK(loaded.maxLights == s.maxLights);
    CHECK(loaded.maxLightsPerCluster == s.maxLightsPerCluster);
    CHECK(loaded.ltcAreaLights == s.ltcAreaLights);
}

TEST_CASE("Sanitize clamps out-of-range clustered-lighting fields", "[rendering][lighting]") {
    RenderingSettings s;
    s.clusterX = 0;
    s.clusterZ = 100000;
    s.maxLightsPerCluster = 0;
    s.maxLights = 0;
    Graphics::Sanitize(s);
    CHECK(s.clusterX >= 1u);
    CHECK(s.clusterZ <= 64u);
    CHECK(s.maxLightsPerCluster >= 1u);
    CHECK(s.maxLights >= 1u);
}

TEST_CASE("NegotiateQuality leaves an ample GPU unchanged with no notice",
          "[rendering][lighting]") {
    Renderer2::RenderQuality q = Graphics::ToRenderQuality(Graphics::TierPreset(QualityTier::Epic));
    Clustered::DeviceLimits limits{1u << 20, u64(4) << 30};  // 4 GiB SSBO range
    std::string notice = "unset";
    Renderer2::RenderQuality out = Clustered::NegotiateQuality(q, limits, &notice);
    CHECK(out == q);
    CHECK(notice.empty());
}

TEST_CASE("NegotiateQuality clamps a weak GPU down and reports it", "[rendering][lighting]") {
    Renderer2::RenderQuality q = Graphics::ToRenderQuality(Graphics::TierPreset(QualityTier::Epic));
    Clustered::DeviceLimits limits{1024u, 65536u};  // tiny SSBO range
    std::string notice;
    Renderer2::RenderQuality out = Clustered::NegotiateQuality(q, limits, &notice);
    CHECK_FALSE(notice.empty());
    // The light-index buffer must now fit the limit.
    u64 clusters = u64(out.clusterX) * out.clusterY * out.clusterZ;
    CHECK(clusters * out.maxLightsPerCluster * 4u <= limits.maxStorageBufferRange);
    CHECK(out.maxLightsPerCluster >= 1u);
}
