#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <string>

#include "Luma/Material/LandscapeMaterial.h"
#include "Luma/MaterialCompiler/Translator.h"
#include "Luma/MaterialGraph/ExpressionRegistry.h"

using namespace Luma;

namespace {

std::string ErrorText(const MaterialCompiler::CompiledMaterial& c) {
    std::string s;
    for (const auto& e : c.errors) s += e.message + "; ";
    return s;
}

}  // namespace

TEST_CASE("Landscape expressions are registered", "[material][landscape]") {
    const auto& reg = MaterialGraph::ExpressionRegistry::Get();
    REQUIRE(reg.Find("LandscapeLayerCoords") != nullptr);
    REQUIRE(reg.Find("LandscapeAutoLayerWeights") != nullptr);
    REQUIRE(reg.Find("LandscapeLayerBlend") != nullptr);
    REQUIRE(reg.Find("LandscapeLayerBlend")->inputs.size() == 5);
}

TEST_CASE("Landscape material spec round-trips through its graph", "[material][landscape]") {
    Material::LandscapeMaterialSpec spec = Material::DefaultLandscapeMaterialSpec(42.0f);
    spec.mappingScale = 7.5f;
    spec.layers[0].baseColorTexture = "/Game/T_Grass";
    spec.layers[1].normalTexture = "/Game/T_Rock_N";
    spec.layers[1].roughness = 0.65f;
    spec.layers[3].enabled = false;
    const auto back = Material::ReadLandscapeMaterialSpec(Material::BuildLandscapeMaterial(spec));
    REQUIRE(back.has_value());
    CHECK_THAT(back->mappingScale, Catch::Matchers::WithinAbs(7.5, 1e-5));
    CHECK(back->layers[0].name == "Grass");
    CHECK(back->layers[0].baseColorTexture == "/Game/T_Grass");
    CHECK_THAT(back->layers[0].tint.y, Catch::Matchers::WithinAbs(spec.layers[0].tint.y, 1e-5));
    CHECK(back->layers[1].normalTexture == "/Game/T_Rock_N");
    CHECK_THAT(back->layers[1].roughness, Catch::Matchers::WithinAbs(0.65, 1e-5));
    CHECK(back->layers[1].slopeRule);
    CHECK_THAT(back->layers[1].slopeMin, Catch::Matchers::WithinAbs(32.0, 1e-5));
    CHECK(back->layers[2].heightRule);
    CHECK_THAT(back->layers[2].heightMin, Catch::Matchers::WithinAbs(42.0, 1e-5));
    CHECK_FALSE(back->layers[3].enabled);
    // An ordinary material is not a landscape material.
    CHECK_FALSE(Material::ReadLandscapeMaterialSpec(Material::GraphMaterial{}).has_value());
}

TEST_CASE("Default landscape material compiles with height/slope weights", "[material][landscape]") {
    const Material::GraphMaterial m = Material::BuildLandscapeMaterial(Material::DefaultLandscapeMaterialSpec(50.0f));
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    CHECK(c.pixelBody.find("LumaLandscapeAutoWeights") != std::string::npos);
    // Snow height threshold made it into the generated code.
    CHECK(c.pixelBody.find("50.0") != std::string::npos);
    // Tints are parameters: Grass/Rock/Snow/Peak Rocks tint each.
    usize tints = 0;
    for (const auto& p : c.parameters) {
        if (p.name.find("Tint") != std::string::npos) ++tints;
    }
    CHECK(tints == 4);
    // A disabled layer drops out of the graph entirely.
    Material::LandscapeMaterialSpec three = Material::DefaultLandscapeMaterialSpec(50.0f);
    three.layers[3].enabled = false;
    const MaterialCompiler::CompiledMaterial c3 =
        MaterialCompiler::Translator(Material::BuildLandscapeMaterial(three), nullptr, {}).Finish();
    REQUIRE(c3.Ok());
    usize tints3 = 0;
    for (const auto& p : c3.parameters) {
        if (p.name.find("Tint") != std::string::npos) ++tints3;
    }
    CHECK(tints3 == 3);
}

TEST_CASE("Landscape material with textures samples by world coords", "[material][landscape]") {
    Material::LandscapeMaterialSpec spec = Material::DefaultLandscapeMaterialSpec();
    spec.layers[0].baseColorTexture = "/Game/T_Grass";
    spec.layers[1].normalTexture = "/Game/T_Rock_N";
    const Material::GraphMaterial m = Material::BuildLandscapeMaterial(spec);
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    CHECK(c.pixelBody.find("LumaLandscapeCoords") != std::string::npos);
    CHECK(c.pixelBody.find("MUnpackNormal") != std::string::npos);
}

TEST_CASE("Landscape triplanar material compiles and round-trips", "[material][landscape]") {
    Material::LandscapeMaterialSpec spec = Material::DefaultLandscapeMaterialSpec();
    spec.triplanar = true;
    spec.triplanarSharpness = 6.0f;
    spec.mappingScale = 5.0f;
    spec.distanceTiling = true;
    spec.distanceTilingScale = 8.0f;
    spec.distanceTilingFade = 2000.0f;
    spec.layers[0].baseColorTexture = "/Game/T_Grass";
    spec.layers[1].baseColorTexture = "/Game/T_Rock";
    spec.layers[1].normalTexture = "/Game/T_Rock_N";

    const Material::GraphMaterial m = Material::BuildLandscapeMaterial(spec);
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    // Triplanar helpers are used, and the planar coords node is not.
    CHECK(c.pixelBody.find("LumaTriplanar(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaTriplanarNormal(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaLandscapeCoords") == std::string::npos);
    // Distance macro tiling reached the generated code.
    CHECK(c.pixelBody.find("2000") != std::string::npos);

    const auto back = Material::ReadLandscapeMaterialSpec(m);
    REQUIRE(back.has_value());
    CHECK(back->triplanar);
    CHECK_THAT(back->triplanarSharpness, Catch::Matchers::WithinAbs(6.0, 1e-5));
    CHECK_THAT(back->mappingScale, Catch::Matchers::WithinAbs(5.0, 1e-5));
    CHECK(back->distanceTiling);
    CHECK_THAT(back->distanceTilingScale, Catch::Matchers::WithinAbs(8.0, 1e-5));
    CHECK_THAT(back->distanceTilingFade, Catch::Matchers::WithinAbs(2000.0, 1e-3));
    CHECK(back->layers[0].baseColorTexture == "/Game/T_Grass");
    CHECK(back->layers[1].normalTexture == "/Game/T_Rock_N");
}

TEST_CASE("Landscape per-layer triplanar / distance overrides are independent",
          "[material][landscape]") {
    using Material::LayerFeature;
    Material::LandscapeMaterialSpec spec = Material::DefaultLandscapeMaterialSpec();
    spec.triplanar = false;   // material defaults off; layers opt in individually
    spec.distanceTiling = false;
    spec.distanceTilingScale = 6.0f;
    spec.distanceTilingFade = 1200.0f;
    // Layer 0: planar with distance tiling only (no triplanar), its own scale/fade.
    spec.layers[0].baseColorTexture = "/Game/T_Grass";
    spec.layers[0].triplanar = LayerFeature::Off;
    spec.layers[0].distanceTiling = LayerFeature::On;
    spec.layers[0].distanceTilingScale = 16.0f;
    spec.layers[0].distanceTilingFade = 800.0f;
    // Layer 1: triplanar only, no distance tiling, its own sharpness.
    spec.layers[1].baseColorTexture = "/Game/T_Rock";
    spec.layers[1].normalTexture = "/Game/T_Rock_N";
    spec.layers[1].triplanar = LayerFeature::On;
    spec.layers[1].distanceTiling = LayerFeature::Off;
    spec.layers[1].triplanarSharpness = 9.0f;
    // Layer 2: plain planar, neither feature.
    spec.layers[2].baseColorTexture = "/Game/T_Snow";
    spec.layers[2].triplanar = LayerFeature::Off;
    spec.layers[2].distanceTiling = LayerFeature::Off;

    const Material::GraphMaterial m = Material::BuildLandscapeMaterial(spec);
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    // Planar-distance (layer 0), triplanar (layer 1) and plain planar (layer 2)
    // each generate their own sampler.
    CHECK(c.pixelBody.find("LumaPlanar(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaTriplanar(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaTriplanarNormal(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaLandscapeCoords") != std::string::npos);  // layer 2's plain sample
    // Layer 0's own fade distance (800), not the material default (1200), reached the code.
    CHECK(c.pixelBody.find("800") != std::string::npos);

    const auto back = Material::ReadLandscapeMaterialSpec(m);
    REQUIRE(back.has_value());
    CHECK(back->layers[0].triplanar == LayerFeature::Off);
    CHECK(back->layers[0].distanceTiling == LayerFeature::On);
    CHECK(back->layers[1].triplanar == LayerFeature::On);
    CHECK(back->layers[1].distanceTiling == LayerFeature::Off);
    CHECK(back->layers[2].triplanar == LayerFeature::Off);
    CHECK(back->layers[2].distanceTiling == LayerFeature::Off);
    // Per-layer numeric overrides survive as resolved values (macro scale / fade
    // for layer 0, sharpness for layer 1).
    CHECK_THAT(Material::ResolveLayerValue(back->layers[0].distanceTilingScale, back->distanceTilingScale),
               Catch::Matchers::WithinAbs(16.0, 1e-3));
    CHECK_THAT(Material::ResolveLayerValue(back->layers[0].distanceTilingFade, back->distanceTilingFade),
               Catch::Matchers::WithinAbs(800.0, 1e-2));
    CHECK_THAT(Material::ResolveLayerValue(back->layers[1].triplanarSharpness, back->triplanarSharpness),
               Catch::Matchers::WithinAbs(9.0, 1e-3));
    // Mixed layers: neither master flag is on.
    CHECK_FALSE(back->triplanar);
    CHECK_FALSE(back->distanceTiling);
}

TEST_CASE("Landscape curvature rule compiles and round-trips", "[material][landscape]") {
    Material::LandscapeMaterialSpec spec = Material::DefaultLandscapeMaterialSpec(50.0f);
    // Dirt (layer 1 here) collects in concave hollows.
    spec.layers[1].baseColorTexture = "/Game/T_Dirt";
    spec.layers[1].heightRule = false;
    spec.layers[1].slopeRule = false;
    spec.layers[1].curvatureRule = true;
    spec.layers[1].curvatureMin = -1.0f;
    spec.layers[1].curvatureMax = -0.1f;
    spec.layers[1].curvatureBlend = 0.25f;

    const Material::GraphMaterial m = Material::BuildLandscapeMaterial(spec);
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    // Curvature feeds the auto-weights path (the curvature helper itself lives
    // in the shader include, validated by the shaderc coverage test).
    CHECK(c.pixelBody.find("LumaLandscapeAutoWeights") != std::string::npos);

    const auto back = Material::ReadLandscapeMaterialSpec(m);
    REQUIRE(back.has_value());
    CHECK(back->layers[1].curvatureRule);
    CHECK_THAT(back->layers[1].curvatureMin, Catch::Matchers::WithinAbs(-1.0, 1e-5));
    CHECK_THAT(back->layers[1].curvatureMax, Catch::Matchers::WithinAbs(-0.1, 1e-5));
    CHECK_THAT(back->layers[1].curvatureBlend, Catch::Matchers::WithinAbs(0.25, 1e-5));
    // A layer without the rule round-trips as disabled.
    CHECK_FALSE(back->layers[2].curvatureRule);
}

TEST_CASE("Landscape height-based blending compiles and round-trips", "[material][landscape]") {
    Material::LandscapeMaterialSpec spec = Material::DefaultLandscapeMaterialSpec();
    spec.heightBlend = true;
    spec.heightBlendContrast = 0.35f;
    spec.layers[0].baseColorTexture = "/Game/T_Grass";
    spec.layers[1].baseColorTexture = "/Game/T_Rock";
    spec.layers[1].heightTexture = "/Game/T_Rock_H";  // its own height map
    // Layer 2 keeps only a tint + base colour (height from base luminance).
    spec.layers[2].baseColorTexture = "/Game/T_Snow";

    const Material::GraphMaterial m = Material::BuildLandscapeMaterial(spec);
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    // The height-blend helper drives the weights, and the auto-weights still feed it.
    CHECK(c.pixelBody.find("LumaLandscapeHeightBlend(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaLandscapeAutoWeights") != std::string::npos);

    const auto back = Material::ReadLandscapeMaterialSpec(m);
    REQUIRE(back.has_value());
    CHECK(back->heightBlend);
    CHECK_THAT(back->heightBlendContrast, Catch::Matchers::WithinAbs(0.35, 1e-5));
    // Layer 1 kept its own height map; layer 2 falls back to base luminance ("").
    CHECK(back->layers[1].heightTexture == "/Game/T_Rock_H");
    CHECK(back->layers[2].heightTexture.empty());
    // The auto layer rules survive the extra node in the weights path.
    CHECK(back->layers[1].slopeRule);
    CHECK(back->layers[2].heightRule);
}

TEST_CASE("Landscape biome masking compiles and round-trips", "[material][landscape]") {
    Material::LandscapeMaterialSpec spec = Material::DefaultLandscapeMaterialSpec();
    spec.biomes = true;
    spec.biomeScale = 350.0f;
    spec.biomeContrast = 2.0f;
    spec.layers[0].baseColorTexture = "/Game/T_Grass";
    spec.layers[0].biomeTintB = {0.7f, 0.5f, 0.3f};          // biome B tint only
    spec.layers[1].baseColorTexture = "/Game/T_Rock";
    spec.layers[1].biomeBaseColorB = "/Game/T_Rock_Red";     // biome B swaps the texture
    spec.layers[1].biomeTintB = {0.9f, 0.6f, 0.5f};

    const Material::GraphMaterial m = Material::BuildLandscapeMaterial(spec);
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    CHECK(c.pixelBody.find("LumaLandscapeBiomeMask(") != std::string::npos);
    CHECK(c.pixelBody.find("350") != std::string::npos);  // region size reached the code

    const auto back = Material::ReadLandscapeMaterialSpec(m);
    REQUIRE(back.has_value());
    CHECK(back->biomes);
    CHECK_THAT(back->biomeScale, Catch::Matchers::WithinAbs(350.0, 1e-3));
    CHECK_THAT(back->biomeContrast, Catch::Matchers::WithinAbs(2.0, 1e-5));
    CHECK_THAT(back->layers[0].biomeTintB.x, Catch::Matchers::WithinAbs(0.7, 1e-5));
    CHECK_THAT(back->layers[0].biomeTintB.z, Catch::Matchers::WithinAbs(0.3, 1e-5));
    CHECK(back->layers[1].biomeBaseColorB == "/Game/T_Rock_Red");
    CHECK(back->layers[1].baseColorTexture == "/Game/T_Rock");
    // The A tint/texture still read back correctly through the biome Lerp.
    CHECK(back->layers[0].baseColorTexture == "/Game/T_Grass");
    CHECK(back->layers[0].name == "Grass");
}

TEST_CASE("Landscape height cache params decode terrain height", "[material][landscape]") {
    const auto p = Material::MakeLandscapeHeightCacheParams(10.0f, -20.0f, 512.0f, 256.0f, 100.0f);
    CHECK_THAT(p.originX, Catch::Matchers::WithinAbs(10.0, 1e-5));
    CHECK_THAT(p.originZ, Catch::Matchers::WithinAbs(-20.0, 1e-5));
    CHECK_THAT(p.sizeX, Catch::Matchers::WithinAbs(512.0, 1e-5));
    CHECK_THAT(p.sizeZ, Catch::Matchers::WithinAbs(256.0, 1e-5));
    CHECK_THAT(p.heightBase, Catch::Matchers::WithinAbs(-100.0, 1e-5));
    CHECK_THAT(p.heightRange, Catch::Matchers::WithinAbs(100.0 * 65535.0 / 32768.0, 1e-3));
    // Stored 0.0 (raw 0) is the lowest point: -heightScale. Stored ~0.5 (raw
    // 32768, the midpoint) decodes to ~0 world height, matching TerrainData.
    CHECK_THAT(p.heightBase + 0.0 * p.heightRange, Catch::Matchers::WithinAbs(-100.0, 1e-4));
    CHECK_THAT(p.heightBase + 0.5 * p.heightRange, Catch::Matchers::WithinAbs(0.0, 0.01));
}

TEST_CASE("Asset-blend wrap injects the contact blend and compiles", "[material][landscape]") {
    // A trivial material: BaseColor <- a constant colour (output pin 0).
    Material::GraphMaterial m;
    auto& g = m.graph;
    const auto col = g.AddNode("Constant3Vector", {-200.0f, 0.0f});
    g.Connect({col, 0}, {g.OutputNode(), 0}, nullptr);

    Material::AssetBlendSettings s;
    s.distance = 1.0f;
    s.strength = 0.8f;
    s.falloff = 2.5f;
    s.roughness = false;  // this bare material has no Roughness source to wrap
    const auto cache = Material::MakeLandscapeHeightCacheParams(0.0f, 0.0f, 630.0f, 630.0f, 256.0f);
    Material::WrapMaterialWithAssetBlend(m, s, cache, std::string(Material::kLandscapeHeightCachePath),
                                         nullptr);

    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    INFO(ErrorText(c));
    REQUIRE(c.Ok());
    CHECK(c.pixelBody.find("LumaLandscapeHeightSample(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaLandscapeContactMask(") != std::string::npos);
    CHECK(c.pixelBody.find("LumaLandscapeAssetBlend(") != std::string::npos);

    // With a landscape spec, the base blends toward the evaluated terrain surface
    // (auto weights by the terrain's slope + layer textures: dirt/cliff/snow).
    Material::GraphMaterial m2;
    m2.graph.Connect({m2.graph.AddNode("Constant3Vector", {-200.0f, 0.0f}), 0}, {m2.graph.OutputNode(), 0},
                     nullptr);
    Material::LandscapeMaterialSpec terrain = Material::DefaultLandscapeMaterialSpec();
    terrain.layers[0].baseColorTexture = "/Game/T_Dirt";
    terrain.layers[1].baseColorTexture = "/Game/T_Rock";  // cliff layer
    Material::WrapMaterialWithAssetBlend(m2, s, cache, std::string(Material::kLandscapeHeightCachePath),
                                         &terrain);
    const MaterialCompiler::CompiledMaterial c2 = MaterialCompiler::Translator(m2, nullptr, {}).Finish();
    INFO(ErrorText(c2));
    REQUIRE(c2.Ok());
    CHECK(c2.pixelBody.find("LumaLandscapeTerrainNormal(") != std::string::npos);
    CHECK(c2.pixelBody.find("LumaLandscapeAutoWeights") != std::string::npos);  // evaluated by terrain slope
    CHECK(c2.pixelBody.find("LumaTriplanar(") != std::string::npos);            // layer textures
    CHECK(c2.pixelBody.find("LumaLandscapeAssetBlend(") != std::string::npos);
}

TEST_CASE("Landscape Layer Blend without layers is an error", "[material][landscape]") {
    Material::GraphMaterial m;
    auto& g = m.graph;
    const auto blend = g.AddNode("LandscapeLayerBlend", {0.0f, 0.0f});
    const auto weights = g.AddNode("LandscapeAutoLayerWeights", {0.0f, 0.0f});
    g.Connect({weights, 0}, {blend, 4}, nullptr);
    g.Connect({blend, 0}, {g.OutputNode(), 0}, nullptr);
    const MaterialCompiler::CompiledMaterial c = MaterialCompiler::Translator(m, nullptr, {}).Finish();
    CHECK_FALSE(c.Ok());
}
