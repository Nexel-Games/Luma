#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>
#include <utility>

#include "Luma/Terrain/TerrainBrush.h"
#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainIO.h"
#include "Luma/Terrain/TerrainMesh.h"
#include "Luma/Terrain/TerrainStreaming.h"

using namespace Luma;
using Catch::Matchers::WithinAbs;

namespace {
Terrain::TerrainConfig GridConfig(u32 components, u32 section = 7) {
    Terrain::TerrainConfig c;
    c.sectionSizeQuads = section;
    c.numComponentsX = components;
    c.numComponentsY = components;
    c.quadSize = 1.0f;
    c.heightScale = 100.0f;
    return c;
}
}  // namespace

TEST_CASE("Streaming proxies group components by the partition grid size", "[terrain][partition]") {
    const Terrain::TerrainConfig cfg = GridConfig(8);
    CHECK(Terrain::ProxyCountX(cfg, 2) == 4);
    CHECK(Terrain::ProxyCountY(cfg, 3) == 3);  // 8 / 3 -> 3 proxies, the last partial
    CHECK(Terrain::ProxyCountX(cfg, 0) == 8);  // 0 treated as 1
}

TEST_CASE("A proxy streams in whole: all its components become resident together", "[terrain][partition]") {
    const Terrain::TerrainConfig cfg = GridConfig(8);  // 56 m square, 7 m components
    Terrain::StreamingConfig s;
    s.loadRadius = 1.0f;  // only the proxy under the camera
    // Camera over component (0,0) in the corner: proxy (0,0) = components 0..1 x 0..1.
    const Math::Vec2 cam{-cfg.ExtentX() * 0.5f + 1.0f, -cfg.ExtentY() * 0.5f + 1.0f};
    const auto cells = Terrain::ComputeDesiredCells(cfg, cam, s, 2);
    REQUIRE(cells.size() == 4);
    std::set<std::pair<i32, i32>> comps;
    for (const auto& c : cells) {
        CHECK(c.proxyX == 0);
        CHECK(c.proxyY == 0);
        comps.insert({c.cx, c.cy});
    }
    CHECK(comps == std::set<std::pair<i32, i32>>{{0, 0}, {1, 0}, {0, 1}, {1, 1}});
}

TEST_CASE("Distant proxies are unloaded as the viewer moves away", "[terrain][partition]") {
    const Terrain::TerrainConfig cfg = GridConfig(8);
    Terrain::StreamingConfig s;
    s.loadRadius = 10.0f;
    const auto near = Terrain::ComputeDesiredCells(cfg, {0.0f, 0.0f}, s, 2);
    const auto far = Terrain::ComputeDesiredCells(cfg, {1000.0f, 1000.0f}, s, 2);
    CHECK_FALSE(near.empty());
    CHECK(near.size() < 64);  // not everything: the far corners stay unloaded
    CHECK(far.empty());
}

TEST_CASE("Component skirt hangs below every border vertex", "[terrain][partition]") {
    Terrain::TerrainData t(GridConfig(2));
    const auto plain = Terrain::BuildComponentMesh(t, 0, 0, 0);
    const auto skirted = Terrain::BuildComponentMesh(t, 0, 0, 0, 2.0f);
    const usize border = 4 * 7;  // 8x8 grid -> 28 border vertices
    REQUIRE(skirted.vertices.size() == plain.vertices.size() + border);
    for (usize i = plain.vertices.size(); i < skirted.vertices.size(); ++i) {
        CHECK_THAT(skirted.vertices[i].position.y, WithinAbs(-2.0, 1e-4));
    }
    CHECK(skirted.indices.size() == plain.indices.size() + border * 6);
    CHECK(skirted.sections.back().indexCount == skirted.indices.size());
    // Every skirt triangle faces away from the component (outward), the same
    // winding rule as the surface (which faces +Y).
    auto faceNormal = [&](usize t) {
        const auto& p0 = skirted.vertices[skirted.indices[t]].position;
        const auto& p1 = skirted.vertices[skirted.indices[t + 1]].position;
        const auto& p2 = skirted.vertices[skirted.indices[t + 2]].position;
        return Math::Cross(p1 - p0, p2 - p0);
    };
    CHECK(faceNormal(0).y > 0.0f);  // surface
    const Math::Vec3 centre{t.Config().ExtentX() * -0.25f, 0.0f, t.Config().ExtentY() * -0.25f};
    for (usize i = plain.indices.size(); i < skirted.indices.size(); i += 3) {
        const auto& p = skirted.vertices[skirted.indices[i]].position;
        const Math::Vec3 n = faceNormal(i);
        CHECK(n.x * (p.x - centre.x) + n.z * (p.z - centre.z) > 0.0f);
    }
}

TEST_CASE("Raycast hits a sculpted hill, not the flat plane", "[terrain][partition]") {
    Terrain::TerrainData t(GridConfig(4));  // 28 m square
    Terrain::SculptBrush b;
    b.centre = {0.0f, 0.0f};
    b.radius = 6.0f;
    b.falloff = 0.0f;
    b.mode = Terrain::SculptMode::Raise;
    b.amount = 10.0f;
    Terrain::ApplySculpt(t, b);
    const f32 top = t.SampleWorldHeight(0.0f, 0.0f);
    REQUIRE(top > 5.0f);

    Math::Vec3 hit;
    REQUIRE(t.Raycast({0.0f, 50.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 200.0f, hit));
    CHECK_THAT(hit.y, WithinAbs(top, 0.05));

    // A grazing ray from the side strikes the hill's flank before the centre.
    REQUIRE(t.Raycast({-13.0f, 3.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 100.0f, hit));
    CHECK(hit.x < 0.0f);
    CHECK_THAT(hit.y, WithinAbs(3.0, 0.05));

    // Rays that miss the footprint or point away return false.
    CHECK_FALSE(t.Raycast({100.0f, 50.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 200.0f, hit));
    CHECK_FALSE(t.Raycast({0.0f, 50.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 200.0f, hit));
}

TEST_CASE("Brush falloff types share the core and edge but differ in between", "[terrain][partition]") {
    using Terrain::BrushFalloffType;
    for (auto type : {BrushFalloffType::Smooth, BrushFalloffType::Linear, BrushFalloffType::Spherical,
                      BrushFalloffType::Tip}) {
        CHECK(Terrain::BrushWeight(0.0f, 10.0f, 1.0f, type) == 1.0f);
        CHECK(Terrain::BrushWeight(10.0f, 10.0f, 1.0f, type) == 0.0f);
        CHECK(Terrain::BrushWeight(2.0f, 10.0f, 0.5f, type) == 1.0f);  // inside the hard core
    }
    // Mid-band ordering: Spherical holds strength, Tip drops away, Linear is 0.5.
    const f32 sphere = Terrain::BrushWeight(5.0f, 10.0f, 1.0f, BrushFalloffType::Spherical);
    const f32 linear = Terrain::BrushWeight(5.0f, 10.0f, 1.0f, BrushFalloffType::Linear);
    const f32 tip = Terrain::BrushWeight(5.0f, 10.0f, 1.0f, BrushFalloffType::Tip);
    CHECK_THAT(linear, WithinAbs(0.5, 1e-5));
    CHECK(sphere > linear);
    CHECK(tip < linear);
}

TEST_CASE("Erosion slumps a cliff and conserves material", "[terrain][partition]") {
    Terrain::TerrainData t(GridConfig(4));  // 29x29 vertices
    // A 20 m step: x < 14 high, the rest low.
    for (u32 y = 0; y < t.VertsY(); ++y)
        for (u32 x = 0; x < t.VertsX(); ++x) t.SetWorldHeight(x, y, x < 14 ? 20.0f : 0.0f);
    auto total = [&] {
        f64 s = 0.0;
        for (u32 y = 0; y < t.VertsY(); ++y)
            for (u32 x = 0; x < t.VertsX(); ++x) s += t.WorldHeight(x, y);
        return s;
    };
    const f64 before = total();
    Terrain::SculptBrush b;
    b.mode = Terrain::SculptMode::Erosion;
    b.centre = {-0.5f, 0.0f};  // on the step
    b.radius = 5.0f;
    b.falloff = 0.0f;
    b.rate = 1.0f;
    REQUIRE(Terrain::ApplySculpt(t, b) > 0);
    const u32 mid = t.VertsY() / 2;
    CHECK(t.WorldHeight(13, mid) < 20.0f);  // the lip came down
    CHECK(t.WorldHeight(14, mid) > 0.0f);   // and landed below
    // u16 quantization only (height scale 100 -> ~0.003 m per step).
    CHECK_THAT(total(), WithinAbs(before, 0.05 * t.VertsX()));
}

TEST_CASE("Height text codec round-trips and rejects bad input", "[terrain][partition]") {
    for (usize count : {usize{1}, usize{2}, usize{3}, usize{64}}) {
        std::vector<u16> h(count);
        for (usize i = 0; i < count; ++i) h[i] = static_cast<u16>(i * 2654435761u);
        const std::string text = Terrain::TerrainIO::EncodeHeights(h);
        CHECK(text.size() % 4 == 0);
        const auto back = Terrain::TerrainIO::DecodeHeights(text, count);
        REQUIRE(back.has_value());
        CHECK(*back == h);
        CHECK_FALSE(Terrain::TerrainIO::DecodeHeights(text, count + 1).has_value());
    }
    CHECK_FALSE(Terrain::TerrainIO::DecodeHeights("abc", 1).has_value());
    CHECK_FALSE(Terrain::TerrainIO::DecodeHeights("a*cd", 1).has_value());
    CHECK_FALSE(Terrain::TerrainIO::DecodeHeights("A=AA", 1).has_value());
}
