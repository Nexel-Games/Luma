#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <string>

#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSerializer.h"

using namespace Luma;
using Catch::Approx;

TEST_CASE("LightComponent round-trips area-shape fields through scene serialization",
          "[scene][lighting]") {
    Scene scene;
    const Entity tube = scene.CreateEntity("Tube");
    auto& light = scene.Registry().emplace<LightComponent>(tube);
    light.type = LightType::Rect;
    light.sourceRadius = 0.25f;
    light.length = 2.5f;
    light.rectWidth = 1.5f;
    light.rectHeight = 0.75f;

    const std::string json = SceneSerializer::SaveToString(scene);
    Scene loaded;
    std::string err;
    REQUIRE(SceneSerializer::LoadFromString(loaded, json, &err));

    bool found = false;
    for (Entity e : loaded.Registry().view<const LightComponent>()) {
        const auto& l = loaded.Registry().get<const LightComponent>(e);
        CHECK(l.type == LightType::Rect);
        CHECK(l.sourceRadius == Approx(0.25f));
        CHECK(l.length == Approx(2.5f));
        CHECK(l.rectWidth == Approx(1.5f));
        CHECK(l.rectHeight == Approx(0.75f));
        found = true;
    }
    CHECK(found);
}
