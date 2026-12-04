#include <catch2/catch_test_macros.hpp>

#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSerializer.h"

using namespace Luma;

TEST_CASE("Landscape layout, partition grid, heights and layers round trip with the scene",
          "[scene][landscape]") {
    Scene scene;
    const Entity terrain = scene.CreateEntity("Landscape");
    auto& source = scene.Registry().emplace<LandscapeComponent>(terrain);
    source.sectionSize = 31;
    source.componentsX = 4;
    source.componentsY = 2;
    source.quadSize = 2.0f;
    source.heightScale = 128.0f;
    source.gridSize = 3;
    source.regionSize = 8;
    source.streamingDistance = 640.0f;
    source.material = "/Game/Landscape/M_Landscape";
    source.heightData = "AAABAAIA";
    source.layers = {{"Grass", "/Game/Materials/M_Grass", true},
                     {"Rock", "/Game/Materials/M_Rock", false}};

    const std::string json = SceneSerializer::SaveToString(scene);
    Scene loaded;
    std::string error;
    REQUIRE(SceneSerializer::LoadFromString(loaded, json, &error));
    const auto view = loaded.Registry().view<const LandscapeComponent>();
    REQUIRE(view.begin() != view.end());
    const auto& result = view.get<const LandscapeComponent>(*view.begin());
    CHECK(result.sectionSize == 31);
    CHECK(result.componentsX == 4);
    CHECK(result.componentsY == 2);
    CHECK(result.quadSize == 2.0f);
    CHECK(result.heightScale == 128.0f);
    CHECK(result.gridSize == 3);
    CHECK(result.regionSize == 8);
    CHECK(result.streamingDistance == 640.0f);
    CHECK(result.material == "/Game/Landscape/M_Landscape");
    CHECK(result.heightData == source.heightData);
    CHECK(result.VertsX() == 4 * 31 + 1);
    CHECK(result.ExtentY() == 2 * 31 * 2.0f);
    REQUIRE(result.layers.size() == 2);
    CHECK(result.layers[0].name == "Grass");
    CHECK(result.layers[0].material == "/Game/Materials/M_Grass");
    CHECK_FALSE(result.layers[1].visible);
}
