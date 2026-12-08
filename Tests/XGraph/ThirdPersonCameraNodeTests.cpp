// Spring-arm third-person camera node: the pure-XGraph follow camera. A Tick ->
// Set Spring Arm Length graph on a camera actor must place the camera on a boom
// behind the player character each frame, so the whole third-person camera rig
// is authorable in XGraph (and runs the same in a packaged build).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <string>

#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Graph/XGraphSerializer.h"
#include "Luma/XGraph/Runtime/XGraphSceneSystem.h"

using namespace Luma;

namespace {

constexpr std::string_view kTick = "xg.lifecycle_and_engine_events.tick";
constexpr std::string_view kSpringArm = "xg.camera_and_projection.set_spring_arm_length";

// The name of a node's single execution input / output pin, discovered rather
// than hard-coded so the test is robust to the pin-name contract.
std::string ExecIn(const XGraph::NodeInstance* n) {
    for (const auto& p : n->inputs)
        if (p.isExec) return p.name;
    return "In";
}
std::string ExecOut(const XGraph::NodeInstance* n) {
    for (const auto& p : n->outputs)
        if (p.isExec) return p.name;
    return "Then";
}

struct TempDir {
    std::filesystem::path path;
    TempDir() {
        std::error_code ec;
        path = std::filesystem::temp_directory_path() / "LumaTPCameraNodeTests";
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path, ec);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

}  // namespace

TEST_CASE("Spring-arm node trails the player on a boom behind and above it",
          "[xgraph][runtime][thirdperson][camera]") {
    Input::Runtime().Reset();  // zero mouse delta -> default yaw 0, pitch -12

    TempDir dir;
    XGraph::Graph graph(1, "TPCamera", XGraph::GraphContextKind::GameplayEventGraph);
    const XGraph::NodeRegistry& reg = XGraph::NodeRegistry::Default();
    auto* tick = graph.AddNode(reg, kTick);
    auto* spring = graph.AddNode(reg, kSpringArm);
    REQUIRE((tick != nullptr && spring != nullptr));
    REQUIRE(graph.ConnectByNodePin(tick->nodeId, ExecOut(tick), spring->nodeId, ExecIn(spring)));

    const auto file = dir.path / "TPCamera.lxgraph";
    std::string saveError;
    REQUIRE(XGraph::GraphSerializer::SaveToFile(graph, file.string(), &saveError));

    Scene scene;
    // Player character at an offset so the expected boom pose is non-trivial.
    Entity player = scene.CreateEntity("Player");
    {
        TransformComponent t;
        t.position = Math::Vec3{2.0f, 0.0f, -3.0f};
        scene.Registry().emplace_or_replace<TransformComponent>(player, t);  // CreateEntity added one
        CharacterControllerComponent cc;
        cc.playerControlled = true;
        scene.Registry().emplace_or_replace<CharacterControllerComponent>(player, cc);
    }
    // Camera actor: a Camera + the spring-arm graph, starting at the origin.
    Entity camera = scene.CreateEntity("ThirdPersonCamera");
    scene.Registry().emplace_or_replace<CameraComponent>(camera);
    auto& xg = scene.Registry().emplace_or_replace<XGraphComponent>(camera);
    xg.graph = "/Game/Blueprints/TPCamera";

    XGraph::XGraphSystemServices services;
    services.resolveGraph = [&file](std::string_view) { return file; };
    XGraph::XGraphSceneSystem system(services);

    system.OnPlayBegin(scene);
    system.Update(scene, 1.0 / 60.0);

    const Math::Vec3 camPos = scene.Registry().get<TransformComponent>(camera).position;
    const Math::Vec3 camRot = scene.Registry().get<TransformComponent>(camera).rotationEuler;

    // Boom: pivot = player + (0,1.6,0); forward(yaw0,pitch-12) = (0, sin(-12), -cos(-12));
    // eye = pivot - forward*4.5.
    const f32 cp = std::cos(Math::Radians(-12.0f));
    const f32 sp = std::sin(Math::Radians(-12.0f));
    const Math::Vec3 pivot{2.0f, 1.6f, -3.0f};
    const Math::Vec3 forward{0.0f, sp, -cp};
    const Math::Vec3 expected = pivot - forward * 4.5f;

    CHECK(camPos.x == Catch::Approx(expected.x).margin(0.01));
    CHECK(camPos.y == Catch::Approx(expected.y).margin(0.01));
    CHECK(camPos.z == Catch::Approx(expected.z).margin(0.01));
    // Behind (+Z) and above the pivot.
    CHECK(camPos.z > pivot.z + 1.0f);
    CHECK(camPos.y > pivot.y);
    // Looks with the boom orientation.
    CHECK(camRot.x == Catch::Approx(-12.0f).margin(0.01));
    CHECK(camRot.y == Catch::Approx(0.0f).margin(0.01));

    system.OnPlayEnd(scene);
    Input::Runtime().Reset();
}
