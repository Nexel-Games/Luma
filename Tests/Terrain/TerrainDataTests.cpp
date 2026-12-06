#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <filesystem>
#include <fstream>
#include <system_error>

#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainIO.h"
#include "Luma/Terrain/TerrainMesh.h"
#include "Luma/Terrain/TerrainStreaming.h"
#include "Luma/Terrain/TerrainBrush.h"

using namespace Luma;
using Catch::Matchers::WithinAbs;

namespace {
Terrain::TerrainConfig SmallConfig() {
    Terrain::TerrainConfig c;
    c.sectionSizeQuads = 7;   // small for fast tests
    c.numComponentsX = 2;
    c.numComponentsY = 2;
    c.quadSize = 1.0f;
    c.heightScale = 100.0f;
    return c;
}
}  // namespace

TEST_CASE("Terrain grid dimensions follow the component/section model", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    // verts per axis = components * sectionSizeQuads + 1 = 2*7 + 1 = 15
    CHECK(t.VertsX() == 15);
    CHECK(t.VertsY() == 15);
    CHECK(t.Config().ComponentCount() == 4);
    CHECK_THAT(t.Config().ExtentX(), WithinAbs(14.0f, 1e-4f));
    // Default config matches the Unreal screenshot: 8 components, 63 quads -> 505.
    Terrain::TerrainConfig ue;
    CHECK(ue.VertsX() == 505);
}

TEST_CASE("A fresh terrain is flat, upward-facing, fully base", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    CHECK_THAT(t.WorldHeight(3, 3), WithinAbs(0.0f, 1e-4f));
    const Math::Vec3 n = t.NormalAt(5, 5);
    CHECK_THAT(n.y, WithinAbs(1.0f, 1e-4f));
    CHECK_THAT(t.SlopeDegrees(5, 5), WithinAbs(0.0f, 1e-3f));
    REQUIRE(t.LayerCount() == 1);
    CHECK(t.Weight(0, 5, 5) == 255);
}

TEST_CASE("Height round-trips through u16 quantization and samples bilinearly", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    t.SetWorldHeight(4, 4, 50.0f);
    // Quantization error is at most heightScale/midpoint ~ 0.0031 units.
    CHECK_THAT(t.WorldHeight(4, 4), WithinAbs(50.0f, 0.01f));

    // Two adjacent verts at 0 and 40 -> midpoint samples ~20.
    t.SetWorldHeight(1, 1, 0.0f);
    t.SetWorldHeight(2, 1, 40.0f);
    const f32 lx0 = t.VertexPosition(1, 1).x;
    const f32 lx1 = t.VertexPosition(2, 1).x;
    const f32 lz = t.VertexPosition(1, 1).z;
    CHECK_THAT(t.SampleWorldHeight((lx0 + lx1) * 0.5f, lz), WithinAbs(20.0f, 0.1f));
}

TEST_CASE("Slope rises as the surface tilts", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    // Raise one vertex: a central-difference normal reads the gradient at the
    // NEIGHBOURS (the peak's own normal still sees symmetric surroundings).
    t.SetWorldHeight(5, 5, 20.0f);
    CHECK(t.SlopeDegrees(6, 5) > 1.0f);
    CHECK(t.SlopeDegrees(4, 5) > 1.0f);
    // A 45-degree ramp: height increases by quadSize each step along x.
    Terrain::TerrainData ramp(SmallConfig());
    for (u32 y = 0; y < ramp.VertsY(); ++y)
        for (u32 x = 0; x < ramp.VertsX(); ++x)
            ramp.SetWorldHeight(x, y, static_cast<f32>(x) * ramp.Config().quadSize);
    CHECK_THAT(ramp.SlopeDegrees(7, 7), WithinAbs(45.0f, 2.0f));
}

TEST_CASE("Layers scope by height: a layer phases in above a band and out below", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    // Build a height gradient from 0 (z=0) up to ~70 (z=max).
    for (u32 y = 0; y < t.VertsY(); ++y)
        for (u32 x = 0; x < t.VertsX(); ++x)
            t.SetWorldHeight(x, y, static_cast<f32>(y) * 5.0f);

    // "Rock" layer scoped to high ground: full weight above 50, faded below.
    Terrain::TerrainLayer rock;
    rock.name = "Rock";
    rock.autoRule.heightEnabled = true;
    rock.autoRule.minHeight = 50.0f;
    rock.autoRule.maxHeight = 1000.0f;
    rock.autoRule.heightBlend = 10.0f;
    const usize rockIdx = t.AddLayer(rock);

    // Low vertex (y=0 -> height 0): rock auto weight ~0.
    CHECK_THAT(t.EvaluateAutoWeight(rockIdx, 5, 0), WithinAbs(0.0f, 1e-3f));
    // High vertex (y=14 -> height 70, well above 50+blend): rock weight ~1.
    CHECK_THAT(t.EvaluateAutoWeight(rockIdx, 5, 14), WithinAbs(1.0f, 1e-3f));
}

TEST_CASE("Baking auto layers normalizes weights to 255 per column", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    for (u32 y = 0; y < t.VertsY(); ++y)
        for (u32 x = 0; x < t.VertsX(); ++x)
            t.SetWorldHeight(x, y, static_cast<f32>(y) * 5.0f);

    Terrain::TerrainLayer rock;
    rock.name = "Rock";
    rock.autoRule.heightEnabled = true;
    rock.autoRule.minHeight = 50.0f;
    rock.autoRule.maxHeight = 1000.0f;
    rock.autoRule.heightBlend = 10.0f;
    t.AddLayer(rock);

    t.BakeAutoLayers();

    // At every vertex the layer weights sum to exactly 255.
    for (u32 y = 0; y < t.VertsY(); ++y) {
        for (u32 x = 0; x < t.VertsX(); ++x) {
            u32 sum = 0;
            for (usize l = 0; l < t.LayerCount(); ++l) sum += t.Weight(l, x, y);
            CHECK(sum == 255);
        }
    }
    // High ground is dominated by rock, low ground by base.
    CHECK(t.Weight(1, 5, 14) > t.Weight(0, 5, 14));   // rock > base up high
    CHECK(t.Weight(0, 5, 0) > t.Weight(1, 5, 0));     // base > rock down low
}

TEST_CASE("Terrain asset survives a binary save/load round-trip", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    for (u32 y = 0; y < t.VertsY(); ++y)
        for (u32 x = 0; x < t.VertsX(); ++x)
            t.SetWorldHeight(x, y, static_cast<f32>((x * 7 + y * 3) % 40));
    Terrain::TerrainLayer rock;
    rock.name = "Rock";
    rock.material = "/Game/Terrain/M_Rock";
    rock.uvScale = 3.5f;
    rock.autoRule.heightEnabled = true;
    rock.autoRule.minHeight = 25.0f;
    rock.autoRule.maxHeight = 500.0f;
    t.AddLayer(rock);
    t.BakeAutoLayers();

    const auto path = std::filesystem::temp_directory_path() / "luma_terrain_roundtrip.lterrain";
    REQUIRE(Terrain::TerrainIO::Write(path, t));

    std::string error;
    auto loaded = Terrain::TerrainIO::Read(path, &error);
    REQUIRE(loaded.has_value());
    CHECK(error.empty());

    CHECK(loaded->VertsX() == t.VertsX());
    CHECK(loaded->VertsY() == t.VertsY());
    CHECK(loaded->LayerCount() == t.LayerCount());
    CHECK(loaded->Layers()[1].name == "Rock");
    CHECK(loaded->Layers()[1].material == "/Game/Terrain/M_Rock");
    CHECK_THAT(loaded->Layers()[1].uvScale, WithinAbs(3.5f, 1e-5f));
    CHECK(loaded->Layers()[1].autoRule.heightEnabled);
    // Height and weight buffers come back byte-identical.
    CHECK(loaded->Heights() == t.Heights());
    CHECK(loaded->Weightmap(0) == t.Weightmap(0));
    CHECK(loaded->Weightmap(1) == t.Weightmap(1));

    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST_CASE("Terrain mesh builder produces a full grid at lod 0", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());  // 15x15 verts
    const MeshData m = Terrain::BuildTerrainMesh(t, 0);
    CHECK(m.vertices.size() == static_cast<usize>(t.VertsX()) * t.VertsY());  // 225
    CHECK(m.indices.size() == static_cast<usize>(t.VertsX() - 1) * (t.VertsY() - 1) * 6);  // 1176
    REQUIRE(m.sections.size() == 1);
    CHECK(m.sections[0].indexCount == m.indices.size());
    // Flat terrain -> every normal points up.
    for (const MeshVertex& v : m.vertices) CHECK_THAT(v.normal.y, WithinAbs(1.0f, 1e-3f));
}

TEST_CASE("Terrain mesh LOD decimates the grid but keeps the extent", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    const MeshData full = Terrain::BuildTerrainMesh(t, 0);
    const MeshData half = Terrain::BuildTerrainMesh(t, 1);
    CHECK(half.vertices.size() < full.vertices.size());
    // The corner vertices (full extent) are present at both LODs.
    const f32 ext = t.Config().ExtentX() * 0.5f;
    auto hasCorner = [&](const MeshData& m, f32 sx, f32 sz) {
        for (const MeshVertex& v : m.vertices)
            if (std::abs(v.position.x - sx) < 1e-3f && std::abs(v.position.z - sz) < 1e-3f)
                return true;
        return false;
    };
    CHECK(hasCorner(half, -ext, -ext));
    CHECK(hasCorner(half, ext, ext));
}

TEST_CASE("Terrain component mesh covers one section", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());  // section = 7 quads
    const MeshData m = Terrain::BuildComponentMesh(t, 0, 0, 0);
    const u32 side = t.Config().sectionSizeQuads + 1;  // 8
    CHECK(m.vertices.size() == static_cast<usize>(side) * side);  // 64
    // Adjacent component shares the seam column (x == component boundary position).
    const MeshData m1 = Terrain::BuildComponentMesh(t, 1, 0, 0);
    const f32 seam = -t.Config().ExtentX() * 0.5f +
                     static_cast<f32>(t.Config().sectionSizeQuads) * t.Config().quadSize;
    auto onSeam = [&](const MeshData& m) {
        for (const MeshVertex& v : m.vertices)
            if (std::abs(v.position.x - seam) < 1e-3f) return true;
        return false;
    };
    CHECK(onSeam(m));
    CHECK(onSeam(m1));
}

TEST_CASE("Brush weight is 1 at the centre and 0 at the edge", "[terrain]") {
    CHECK_THAT(Terrain::BrushWeight(0.0f, 10.0f, 0.5f), WithinAbs(1.0f, 1e-4f));
    CHECK_THAT(Terrain::BrushWeight(10.0f, 10.0f, 0.5f), WithinAbs(0.0f, 1e-4f));
    CHECK(Terrain::BrushWeight(15.0f, 10.0f, 0.5f) == 0.0f);        // outside
    // Hard edge (falloff 0): full strength until the very edge.
    CHECK_THAT(Terrain::BrushWeight(9.0f, 10.0f, 0.0f), WithinAbs(1.0f, 1e-4f));
    // Feathered (falloff 1): strictly decreasing from the centre.
    CHECK(Terrain::BrushWeight(3.0f, 10.0f, 1.0f) > Terrain::BrushWeight(7.0f, 10.0f, 1.0f));
}

TEST_CASE("Sculpt raise lifts the centre and leaves far ground alone", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());  // 15x15, extent 14, centre vertex (7,7)
    Terrain::SculptBrush b;
    b.centre = {0.0f, 0.0f};
    b.radius = 4.0f;
    b.amount = 10.0f;
    b.mode = Terrain::SculptMode::Raise;
    const u32 touched = Terrain::ApplySculpt(t, b);
    CHECK(touched > 0);
    CHECK_THAT(t.WorldHeight(7, 7), WithinAbs(10.0f, 0.05f));
    CHECK_THAT(t.WorldHeight(0, 0), WithinAbs(0.0f, 0.05f));  // corner is outside the brush
    // Erase (negative amount) pushes it back down.
    b.amount = -10.0f;
    Terrain::ApplySculpt(t, b);
    CHECK_THAT(t.WorldHeight(7, 7), WithinAbs(0.0f, 0.1f));
}

TEST_CASE("Sculpt flatten pulls the surface toward a target height", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    for (u32 y = 0; y < t.VertsY(); ++y)
        for (u32 x = 0; x < t.VertsX(); ++x) t.SetWorldHeight(x, y, 20.0f);
    Terrain::SculptBrush b;
    b.centre = {0.0f, 0.0f};
    b.radius = 10.0f;
    b.mode = Terrain::SculptMode::Flatten;
    b.flattenHeight = 0.0f;
    b.rate = 1.0f;
    Terrain::ApplySculpt(t, b);
    CHECK_THAT(t.WorldHeight(7, 7), WithinAbs(0.0f, 0.1f));  // centre fully flattened
}

TEST_CASE("Sculpt smooth knocks down a spike", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    t.SetWorldHeight(7, 7, 30.0f);  // lone spike, neighbours at 0
    Terrain::SculptBrush b;
    b.centre = {0.0f, 0.0f};
    b.radius = 2.5f;
    b.mode = Terrain::SculptMode::Smooth;
    b.rate = 1.0f;
    Terrain::ApplySculpt(t, b);
    CHECK(t.WorldHeight(7, 7) < 15.0f);  // pulled toward the neighbour average (0)
}

TEST_CASE("Sculpt noise is deterministic for a seed", "[terrain]") {
    Terrain::TerrainData a(SmallConfig()), c(SmallConfig());
    Terrain::SculptBrush b;
    b.centre = {0.0f, 0.0f};
    b.radius = 6.0f;
    b.mode = Terrain::SculptMode::Noise;
    b.amount = 8.0f;
    b.noiseSeed = 99;
    Terrain::ApplySculpt(a, b);
    Terrain::ApplySculpt(c, b);
    CHECK(a.Heights() == c.Heights());          // reproducible
    CHECK(a.Heights() != Terrain::TerrainData(SmallConfig()).Heights());  // something changed
}

TEST_CASE("Paint raises a layer and keeps columns normalized", "[terrain]") {
    Terrain::TerrainData t(SmallConfig());
    Terrain::TerrainLayer rock;
    rock.name = "Rock";
    const usize rockIdx = t.AddLayer(rock);  // starts at weight 0
    Terrain::PaintBrush b;
    b.centre = {0.0f, 0.0f};
    b.radius = 4.0f;
    b.layer = rockIdx;
    b.rate = 1.0f;
    const u32 touched = Terrain::ApplyPaint(t, b);
    CHECK(touched > 0);
    CHECK(t.Weight(rockIdx, 7, 7) > 0);              // rock painted in at the centre
    CHECK(t.Weight(rockIdx, 7, 7) > t.Weight(0, 7, 7));
    // Columns still sum to 255 everywhere.
    for (u32 y = 0; y < t.VertsY(); ++y)
        for (u32 x = 0; x < t.VertsX(); ++x)
            CHECK(static_cast<u32>(t.Weight(0, x, y)) + t.Weight(rockIdx, x, y) == 255);
}

TEST_CASE("Streaming LOD rises with distance and clamps", "[terrain]") {
    Terrain::StreamingConfig cfg;
    cfg.lod0Distance = 10.0f;
    cfg.lodStepDistance = 20.0f;
    cfg.maxLod = 3;
    CHECK(Terrain::LodForDistance(0.0f, cfg) == 0);
    CHECK(Terrain::LodForDistance(10.0f, cfg) == 0);
    CHECK(Terrain::LodForDistance(15.0f, cfg) == 1);
    CHECK(Terrain::LodForDistance(35.0f, cfg) == 2);
    CHECK(Terrain::LodForDistance(100000.0f, cfg) == 3);  // clamped
    // Monotonic non-decreasing.
    u32 prev = 0;
    for (f32 d = 0.0f; d < 200.0f; d += 7.0f) {
        const u32 lod = Terrain::LodForDistance(d, cfg);
        CHECK(lod >= prev);
        prev = lod;
    }
}

TEST_CASE("Streaming selects cells around the camera, nearest first", "[terrain]") {
    Terrain::TerrainConfig t;
    t.sectionSizeQuads = 7;
    t.numComponentsX = 4;
    t.numComponentsY = 4;
    t.quadSize = 1.0f;  // component = 7 units, extent = 28

    Terrain::StreamingConfig big;
    big.loadRadius = 1000.0f;
    big.lod0Distance = 5.0f;
    big.lodStepDistance = 5.0f;
    const auto all = Terrain::ComputeDesiredCells(t, {0.0f, 0.0f}, big);
    CHECK(all.size() == 16);  // every component within the huge radius
    // Sorted nearest-first, and the closest cell is full detail.
    for (usize i = 1; i < all.size(); ++i)
        CHECK(all[i].centreDistance >= all[i - 1].centreDistance);
    CHECK(all.front().lod == 0);
    CHECK(all.back().lod > 0);  // far corner is coarser

    // A tight radius drops the outer ring.
    Terrain::StreamingConfig tight = big;
    tight.loadRadius = 8.0f;
    const auto few = Terrain::ComputeDesiredCells(t, {0.0f, 0.0f}, tight);
    CHECK(few.size() > 0);
    CHECK(few.size() < 16);
}

TEST_CASE("Streaming on a degenerate terrain returns nothing", "[terrain]") {
    Terrain::TerrainConfig t;
    t.numComponentsX = 0;
    CHECK(Terrain::ComputeDesiredCells(t, {0.0f, 0.0f}, {}).empty());
}

TEST_CASE("Terrain reader rejects a corrupt header", "[terrain]") {
    const auto path = std::filesystem::temp_directory_path() / "luma_terrain_bad.lterrain";
    {
        std::ofstream bad(path, std::ios::binary);
        const char junk[32] = {'X', 'X', 'X', 'X'};
        bad.write(junk, sizeof(junk));
    }
    std::string error;
    auto loaded = Terrain::TerrainIO::Read(path, &error);
    CHECK_FALSE(loaded.has_value());
    CHECK_FALSE(error.empty());
    std::error_code ec;
    std::filesystem::remove(path, ec);
}
