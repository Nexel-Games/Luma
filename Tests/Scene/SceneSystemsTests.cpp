#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexcept>
#include "Luma/Scene/SceneSystems.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Components.h"

using namespace Luma;

namespace {
struct Counter final : ISceneSystem {
    Counter(std::string id, std::vector<std::string>& log) : id(std::move(id)), log(log) {}
    std::string_view Id() const override { return id; }
    void OnPlayBegin(Scene&) override { log.push_back("begin " + id); }
    void FixedUpdate(Scene& scene, f64) override { ++ticks; scene.CreateEntity("spawned"); }
    void Update(Scene&, f64) override { ++updates; }
    void OnPlayEnd(Scene&) override { log.push_back("end " + id); }
    std::string id;
    std::vector<std::string>& log;
    int ticks = 0, updates = 0;
};
}

TEST_CASE("Play owns its scene and runs sorted systems with bounded fixed steps", "[scene][play]") {
    Scene scene;
    // Leave a hole so a sequentially-created copy would assign different ids.
    const Entity unused = scene.CreateEntity("unused");
    auto parent = scene.CreateEntity("parent");
    SetParent(scene, scene.CreateEntity("child"), parent);
    scene.DestroyEntity(unused);
    auto& unresolved = scene.Registry().emplace<UnresolvedComponents>(parent);
    unresolved.payloads.push_back({"Curve", "Test.Curves", SerialValue(17)});
    unresolved.keyOrder = {"Name", "Transform", "Curve"};
    const auto before = SceneSerializer::SaveToString(scene);
    SceneSystemRegistry registry;
    std::vector<std::string> events;
    RegistrationSet registrations;
    registrations.Add(registry.Register(std::make_unique<Counter>("C", events), 1));
    registrations.Add(registry.Register(std::make_unique<Counter>("B", events), 0));
    auto a = std::make_unique<Counter>("A", events);
    auto* counter = a.get();
    registrations.Add(registry.Register(std::move(a), 0));
    std::string error;
    CHECK_FALSE(registry.Register(std::make_unique<Counter>("A", events), 99, &error));
    CHECK_FALSE(error.empty());
    SceneRunner runner(registry);
    REQUIRE(runner.Begin(scene, {0.125, 3}, &error));
    CHECK(SceneSerializer::SaveToString(*runner.PlayScene()) == before);
    REQUIRE(runner.PlayScene()->IsValid(parent));
    CHECK(runner.PlayScene()->Registry().get<NameComponent>(parent).name == "parent");
    REQUIRE(runner.PlayScene()->Registry().get<UnresolvedComponents>(parent).Find("Curve"));
    CHECK(events == std::vector<std::string>{"begin A", "begin B", "begin C"});
    runner.Tick(0.375);
    CHECK(counter->ticks == 3);
    runner.Tick(2.0);
    CHECK(counter->ticks == 6);
    runner.Tick(0.0625);
    CHECK(counter->ticks == 6);
    runner.SetPaused(true);
    runner.Tick(1);
    CHECK(counter->updates == 3);
    runner.Step();
    CHECK(counter->ticks == 7);
    CHECK(counter->updates == 4);
    REQUIRE(runner.PlayScene()->EntityCount() > scene.EntityCount());
    runner.End();
    CHECK(events == std::vector<std::string>{"begin A","begin B","begin C","end C","end B","end A"});
    CHECK(SceneSerializer::SaveToString(scene) == before);
    CHECK_FALSE(runner.PlayScene());
}

TEST_CASE("Removing a playing system ends it once before its token returns", "[scene][play]") {
    std::vector<std::string> events;
    SceneSystemRegistry registry;
    Scene scene;
    auto token = registry.Register(std::make_unique<Counter>("Test", events), 0);
    SceneRunner runner(registry);
    REQUIRE(runner.Begin(scene));
    token.Reset();
    runner.Tick(1.0);
    runner.End();
    CHECK(events == std::vector<std::string>{"begin Test", "end Test"});
}

TEST_CASE("Failed play startup unwinds initialized systems", "[scene][play]") {
    struct Failing final : ISceneSystem {
        std::string_view Id() const override { return "Failing"; }
        void OnPlayBegin(Scene&) override { throw std::runtime_error("setup failed"); }
    };
    std::vector<std::string> events;
    Scene scene;
    SceneSystemRegistry registry;
    auto first = registry.Register(std::make_unique<Counter>("First", events), 0);
    auto failure = registry.Register(std::make_unique<Failing>(), 1);
    auto last = registry.Register(std::make_unique<Counter>("Last", events), 2);
    SceneRunner runner(registry);
    std::string error;
    CHECK_FALSE(runner.Begin(scene, {}, &error));
    CHECK(error.find("Failing") != std::string::npos);
    CHECK_FALSE(runner.PlayScene());
    CHECK(events == std::vector<std::string>{"begin First", "end First"});
}

TEST_CASE("Play mode advances animation player time by speed", "[scene][animation][play]") {
    Scene authoring;
    const Entity actor = authoring.CreateEntity("Animated");
    AnimationPlayerComponent& player =
        authoring.Registry().emplace<AnimationPlayerComponent>(actor);
    player.clip = "/Game/Animations/Walk";
    player.playing = true;
    player.speed = 2.0f;
    player.timeSeconds = 0.25;

    SceneRunner runner;
    REQUIRE(runner.Begin(authoring, {0.25, 1}));
    runner.Tick(0.25);
    REQUIRE(runner.PlayScene() != nullptr);
    const auto& playPlayer =
        runner.PlayScene()->Registry().get<AnimationPlayerComponent>(actor);
    CHECK(playPlayer.timeSeconds == Catch::Approx(0.75));
    CHECK(playPlayer.playing);
}

TEST_CASE("Character controller moves and faces its input in play mode", "[scene][character][play]") {
    Scene authoring;
    const Entity actor = authoring.CreateEntity("Character");
    auto& controller = authoring.Registry().emplace<CharacterControllerComponent>(actor);
    controller.moveSpeed = 4.0f;
    controller.inputForward = 1.0f;
    controller.inputRight = 1.0f;

    SceneRunner runner;
    REQUIRE(runner.Begin(authoring, {0.25, 1}));
    auto& playController = runner.PlayScene()->Registry().get<CharacterControllerComponent>(actor);
    playController.inputForward = 1.0f;
    playController.inputRight = 1.0f;
    runner.Tick(0.25);
    const auto& transform = runner.PlayScene()->Registry().get<TransformComponent>(actor);
    CHECK(transform.position.x == Catch::Approx(0.7071067f));
    CHECK(transform.position.z == Catch::Approx(0.7071067f));
    CHECK(transform.rotationEuler.y == Catch::Approx(45.0f));
}
