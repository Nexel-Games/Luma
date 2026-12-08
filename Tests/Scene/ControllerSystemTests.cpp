#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/SceneSystems.h"

using namespace Luma;

namespace {
// Clears the process-wide play input on scope exit so tests never leak keys.
struct RuntimeInputGuard {
    RuntimeInputGuard() { Input::Runtime().Reset(); }
    ~RuntimeInputGuard() { Input::Runtime().Reset(); }
};

Entity AddCamera(Scene& scene, bool primary) {
    Entity e = scene.CreateEntity("Camera");
    auto& reg = scene.Registry();
    reg.emplace_or_replace<TransformComponent>(e);
    CameraComponent cam;
    cam.primary = primary;
    reg.emplace_or_replace<CameraComponent>(e, cam);
    return e;
}
}  // namespace

TEST_CASE("Play leaves a lone primary camera static; an authored Controller makes it fly",
          "[scene][play][controller]") {
    // Play deliberately does NOT attach a fly controller to the camera (commit
    // 0ab03d02): the game view reflects the camera as authored. A developer makes
    // the camera movable by adding a ControllerComponent themselves.
    RuntimeInputGuard guard;
    Scene authoring;
    AddCamera(authoring, false);
    const Entity primary = AddCamera(authoring, true);

    SECTION("a lone primary camera gets no controller and stays put under input") {
        SceneRunner runner;
        REQUIRE(runner.Begin(authoring));
        Scene& play = *runner.PlayScene();
        CHECK_FALSE(play.Registry().all_of<ControllerComponent>(primary));
        const Math::Vec3 start = play.Registry().get<TransformComponent>(primary).position;
        Input::Runtime().OnKey(static_cast<i32>(Input::Key::W), true);
        Input::Runtime().NewFrame();
        runner.Tick(0.1);
        const Math::Vec3 after = play.Registry().get<TransformComponent>(primary).position;
        CHECK(after.z == Catch::Approx(start.z));
        CHECK(after.x == Catch::Approx(start.x));
        runner.End();
    }

    SECTION("an authored ControllerComponent moves the camera from input") {
        authoring.Registry().emplace<ControllerComponent>(primary);
        SceneRunner runner;
        REQUIRE(runner.Begin(authoring));
        Scene& play = *runner.PlayScene();
        REQUIRE(play.Registry().all_of<ControllerComponent>(primary));
        const Math::Vec3 start = play.Registry().get<TransformComponent>(primary).position;
        Input::Runtime().OnKey(static_cast<i32>(Input::Key::W), true);
        Input::Runtime().NewFrame();
        runner.Tick(0.1);
        const Math::Vec3 moved = play.Registry().get<TransformComponent>(primary).position;
        // Identity rotation looks down -Z: forward motion decreases z.
        CHECK(moved.z < start.z - 0.1f);
        CHECK(moved.x == Catch::Approx(start.x));
        runner.End();
    }
}

TEST_CASE("Play does not add a fly camera when a player character takes the movement keys",
          "[scene][play][controller]") {
    RuntimeInputGuard guard;
    Scene authoring;
    const Entity camera = AddCamera(authoring, true);
    Entity hero = authoring.CreateEntity("Hero");
    authoring.Registry().emplace_or_replace<TransformComponent>(hero);
    authoring.Registry().emplace_or_replace<CharacterControllerComponent>(hero);

    SceneRunner runner;
    REQUIRE(runner.Begin(authoring));
    CHECK_FALSE(runner.PlayScene()->Registry().all_of<ControllerComponent>(camera));
    runner.End();
}
