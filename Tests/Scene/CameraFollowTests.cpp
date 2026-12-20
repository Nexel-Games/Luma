// Camera-follow component/system tests and verification that the shipped project
// templates load with the gameplay wiring that makes each one playable.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Scene/SceneSystems.h"

using namespace Luma;

namespace {
Entity FindEntityByName(Scene& scene, const std::string& name) {
    for (Entity e : scene.Registry().view<NameComponent>())
        if (scene.Registry().get<NameComponent>(e).name == name) return e;
    return kNullEntity;
}

std::string ReadFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::filesystem::path TemplateScene(const char* folder, const char* file) {
    return std::filesystem::path(LUMA_SOURCE_DIR) / "Content" / "Editor" / "Templates" / folder /
           "Assets" / "Scenes" / file;
}
}  // namespace

TEST_CASE("CameraFollowComponent round-trips through scene serialization", "[scene][camerafollow]") {
    Scene scene;
    Entity cam = scene.CreateEntity("Cam");
    CameraFollowComponent cf;
    cf.targetName = "Hero";
    cf.offset = {1.0f, 4.0f, -8.0f};
    cf.offsetInTargetSpace = true;
    cf.lookAtTarget = true;
    cf.lookAtOffset = {0.0f, 1.5f, 0.0f};
    cf.positionSmoothing = 7.5f;
    scene.Registry().emplace<CameraFollowComponent>(cam, cf);

    const std::string json = SceneSerializer::SaveToString(scene);
    Scene loaded;
    std::string err;
    REQUIRE(SceneSerializer::LoadFromString(loaded, json, &err));

    Entity lc = FindEntityByName(loaded, "Cam");
    REQUIRE(lc != kNullEntity);
    REQUIRE(loaded.Registry().all_of<CameraFollowComponent>(lc));
    const auto& out = loaded.Registry().get<CameraFollowComponent>(lc);
    CHECK(out.targetName == "Hero");
    CHECK(out.offset.y == Catch::Approx(4.0f));
    CHECK(out.offset.z == Catch::Approx(-8.0f));
    CHECK(out.offsetInTargetSpace);
    CHECK(out.lookAtOffset.y == Catch::Approx(1.5f));
    CHECK(out.positionSmoothing == Catch::Approx(7.5f));
}

TEST_CASE("CameraFollow system tracks its target during Play", "[scene][camerafollow][play]") {
    Scene authoring;
    Entity hero = authoring.CreateEntity("Hero");
    authoring.Registry().get<TransformComponent>(hero).position = {0.0f, 0.0f, 0.0f};

    Entity cam = authoring.CreateEntity("Follow Cam");
    CameraComponent camera;
    camera.primary = true;
    authoring.Registry().emplace<CameraComponent>(cam, camera);
    CameraFollowComponent cf;
    cf.targetName = "Hero";
    cf.offset = {0.0f, 5.0f, -10.0f};
    cf.offsetInTargetSpace = false;
    cf.lookAtTarget = true;
    cf.positionSmoothing = 0.0f;  // snap for a deterministic check
    authoring.Registry().emplace<CameraFollowComponent>(cam, cf);

    SceneRunner runner;
    REQUIRE(runner.Begin(authoring));
    Scene& play = *runner.PlayScene();
    runner.Tick(0.016);

    Entity pcam = FindEntityByName(play, "Follow Cam");
    Entity phero = FindEntityByName(play, "Hero");
    REQUIRE(pcam != kNullEntity);
    REQUIRE(phero != kNullEntity);

    const Math::Vec3 camPos0 = play.Registry().get<TransformComponent>(pcam).position;
    CHECK(camPos0.x == Catch::Approx(0.0f).margin(0.01));
    CHECK(camPos0.y == Catch::Approx(5.0f).margin(0.01));
    CHECK(camPos0.z == Catch::Approx(-10.0f).margin(0.01));
    // Above and behind, looking at the target: pitch tips down (negative).
    CHECK(play.Registry().get<TransformComponent>(pcam).rotationEuler.x < 0.0f);

    // Move the target; the camera tracks it.
    play.Registry().get<TransformComponent>(phero).position = {10.0f, 0.0f, 4.0f};
    runner.Tick(0.016);
    const Math::Vec3 camPos1 = play.Registry().get<TransformComponent>(pcam).position;
    CHECK(camPos1.x == Catch::Approx(10.0f).margin(0.01));
    CHECK(camPos1.z == Catch::Approx(-6.0f).margin(0.01));  // 4 + (-10)
    runner.End();
}

TEST_CASE("Shipped templates load with playable gameplay wiring", "[scene][templates]") {
    auto load = [](const std::filesystem::path& file, Scene& out) {
        const std::string json = ReadFile(file);
        REQUIRE_FALSE(json.empty());
        std::string err;
        INFO("loading " << file.string() << " : " << err);
        REQUIRE(SceneSerializer::LoadFromString(out, json, &err));
    };

    SECTION("First Person: the camera is a player controller") {
        Scene s;
        load(TemplateScene("FirstPerson", "Main.lscene"), s);
        Entity cam = FindEntityByName(s, "First Person Camera");
        REQUIRE(cam != kNullEntity);
        REQUIRE(s.Registry().all_of<CameraComponent>(cam));
        REQUIRE(s.Registry().all_of<ControllerComponent>(cam));
        CHECK_FALSE(s.Registry().get<ControllerComponent>(cam).holdRightMouseToLook);
        CHECK(s.Registry().get<ControllerComponent>(cam).moveOnGroundPlane);
    }

    SECTION("Top Down: a player character and an overhead follow camera") {
        Scene s;
        load(TemplateScene("TopDown", "Main.lscene"), s);
        Entity player = FindEntityByName(s, "Player");
        Entity cam = FindEntityByName(s, "Top Down Camera");
        REQUIRE(player != kNullEntity);
        REQUIRE(cam != kNullEntity);
        REQUIRE(s.Registry().all_of<CharacterControllerComponent>(player));
        CHECK(s.Registry().get<CharacterControllerComponent>(player).playerControlled);
        REQUIRE(s.Registry().all_of<CameraFollowComponent>(cam));
        CHECK(s.Registry().get<CameraFollowComponent>(cam).targetName == "Player");
    }

    SECTION("Third Person: a controllable character and a follow camera") {
        Scene s;
        load(TemplateScene("ThirdPerson", "ThirdPerson.lscene"), s);
        Entity ch = FindEntityByName(s, "PlayerCharacter");
        Entity cam = FindEntityByName(s, "Third Person Camera");
        REQUIRE(ch != kNullEntity);
        REQUIRE(cam != kNullEntity);
        REQUIRE(s.Registry().all_of<CharacterControllerComponent>(ch));
        CHECK(s.Registry().get<CharacterControllerComponent>(ch).playerControlled);
        REQUIRE(s.Registry().all_of<MeshRendererComponent>(ch));  // a visible body
        REQUIRE(s.Registry().all_of<CameraFollowComponent>(cam));
        CHECK(s.Registry().get<CameraFollowComponent>(cam).targetName == "PlayerCharacter");
    }

    SECTION("Empty: a minimal lit scene with a primary camera") {
        Scene s;
        load(TemplateScene("Empty", "Main.lscene"), s);
        bool hasPrimaryCamera = false, hasLight = false;
        for (Entity e : s.Registry().view<CameraComponent>())
            if (s.Registry().get<CameraComponent>(e).primary) hasPrimaryCamera = true;
        for (Entity e : s.Registry().view<LightComponent>()) { (void)e; hasLight = true; }
        CHECK(hasPrimaryCamera);
        CHECK(hasLight);
    }
}
