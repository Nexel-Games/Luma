#include <catch2/catch_test_macros.hpp>

#include "Luma/Navigation/NavigationService.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/NavigationSceneSystem.h"
#include "Luma/Scene/SceneSystems.h"
#include "Luma/Terrain/TerrainIO.h"

using namespace Luma;

TEST_CASE("Navigation service routes around obstacle volumes", "[navigation]") {
    Navigation::NavigationService navigation;
    Navigation::BuildSettings settings;
    settings.bounds = {{0, 0, 0}, {1000, 100, 1000}};
    settings.cellSize = 100.0f;
    settings.agentRadius = 0.0f;
    settings.obstacles.push_back({{400, 0, 200}, {600, 100, 800}});
    REQUIRE(navigation.Rebuild(settings));

    const auto path = navigation.FindPath({100, 0, 500}, {900, 0, 500}, false);
    REQUIRE(path);
    REQUIRE_FALSE(path.partial);
    REQUIRE(path.points.size() > 2);
    REQUIRE(path.length > 800.0f);
    REQUIRE(navigation.IsReachable({100, 0, 500}, {900, 0, 500}));
}

TEST_CASE("Navigation service projects, samples and rejects blocked paths", "[navigation]") {
    Navigation::NavigationService navigation;
    Navigation::BuildSettings settings;
    settings.bounds = {{0, 0, 0}, {400, 100, 400}};
    settings.cellSize = 100.0f;
    settings.obstacles.push_back({{100, 0, 0}, {300, 100, 400}});
    REQUIRE(navigation.Rebuild(settings));
    REQUIRE_FALSE(navigation.IsReachable({50, 0, 50}, {350, 0, 50}));

    Math::Vec3 projected;
    REQUIRE(navigation.ProjectPoint({150, 0, 50}, projected));
    REQUIRE((projected.x < 100.0f || projected.x > 300.0f));
    Math::Vec3 random;
    REQUIRE(navigation.RandomReachablePoint({50, 0, 50}, 100.0f, 7, random));
    REQUIRE(random.x < 100.0f);
}

TEST_CASE("Navigation service does not cross a step above the configured agent limit", "[navigation]") {
    Navigation::NavigationService navigation;
    Navigation::BuildSettings settings;
    settings.bounds = {{0, 0, 0}, {3, 10, 1}};
    settings.cellSize = 1.0f;
    settings.maxStepHeight = 0.35f;
    settings.surfaceSampler = [](float x, float, Math::Vec3& surface, float& slope) {
        surface = {x, x < 1.5f ? 0.0f : 1.0f, 0.5f};
        slope = 0.0f;
        return true;
    };
    REQUIRE(navigation.Rebuild(settings));
    REQUIRE_FALSE(navigation.IsReachable({0.5f, 0.0f, 0.5f}, {2.5f, 1.0f, 0.5f}));
}

TEST_CASE("Navigation links connect otherwise separated walkable regions", "[navigation]") {
    Navigation::NavigationService navigation;
    Navigation::BuildSettings settings;
    settings.bounds = {{0, 0, 0}, {600, 100, 300}};
    settings.cellSize = 100.0f;
    settings.obstacles.push_back({{200, 0, 0}, {400, 100, 300}});
    REQUIRE(navigation.Rebuild(settings));
    REQUIRE_FALSE(navigation.IsReachable({50, 0, 150}, {550, 0, 150}));

    settings.links.push_back({{150, 0, 150}, {450, 0, 150}, true, 1.0f});
    REQUIRE(navigation.Rebuild(settings));
    const auto path = navigation.FindPath({50, 0, 150}, {550, 0, 150}, false);
    REQUIRE(path);
    REQUIRE_FALSE(path.partial);
    REQUIRE(path.points.size() >= 4);
}

TEST_CASE("Navigation worlds are isolated across scene and play copies", "[navigation][scene]") {
    Scene authoring;
    Navigation::BuildSettings settings;
    settings.bounds = {{0, 0, 0}, {400, 100, 400}};
    settings.cellSize = 100.0f;
    REQUIRE(authoring.Navigation().RequestRebuild(settings));

    Scene runtime;
    REQUIRE_FALSE(runtime.Navigation().Service().IsBuilt());
    REQUIRE(authoring.Navigation().Service().IsBuilt());
    runtime.Navigation().Clear();
    REQUIRE(authoring.Navigation().Service().IsBuilt());
}

TEST_CASE("Navigation scene build consumes placed bounds and carving obstacles", "[navigation][scene]") {
    Scene scene;
    const Entity bounds = scene.CreateEntity("Nav Bounds");
    scene.Registry().emplace<NavMeshBoundsVolumeComponent>(bounds).boundsExtent = {5, 2, 5};
    const Entity obstacle = scene.CreateEntity("Crate");
    scene.Registry().get<TransformComponent>(obstacle).position = {0, 0, 0};
    scene.Registry().emplace<NavigationObstacleComponent>(obstacle).boundsExtent = {0.25f, 1, 5};

    std::size_t obstacleCount = 0;
    REQUIRE(BuildNavigation(scene, &obstacleCount));
    REQUIRE(obstacleCount == 1);
    REQUIRE(scene.Navigation().Service().IsBuilt());
    REQUIRE_FALSE(scene.Navigation().Service().IsReachable({-4, 0, 0}, {4, 0, 0}));
    REQUIRE(scene.Navigation().Service().IsReachable({-4, 0, -4}, {-3, 0, -3}));
}

TEST_CASE("Navigation bounds honor moved, scaled and rotated transforms", "[navigation][scene]") {
    Scene scene;
    const Entity bounds = scene.CreateEntity("Rotated Nav Bounds");
    auto& transform = scene.Registry().get<TransformComponent>(bounds);
    transform.position = {20, 3, -10};
    transform.rotationEuler = {0, 45, 0};
    transform.scale = {2, 1, 0.5f};
    scene.Registry().emplace<NavMeshBoundsVolumeComponent>(bounds).boundsExtent = {4, 2, 4};

    REQUIRE(BuildNavigation(scene));
    // These points lie in the transformed volume's world AABB. A transform
    // change must rebuild a region around the authored volume, not around origin.
    REQUIRE(scene.Navigation().Service().IsReachable({16, 3, -10}, {24, 3, -10}));
}

TEST_CASE("Navigation bakes cells onto the serialized landscape surface", "[navigation][terrain]") {
    Scene scene;
    const Entity landscapeEntity = scene.CreateEntity("Landscape");
    auto& landscape = scene.Registry().emplace<LandscapeComponent>(landscapeEntity);
    landscape.sectionSize = 2;
    landscape.componentsX = 1;
    landscape.componentsY = 1;
    landscape.quadSize = 1.0f;
    landscape.heightScale = 10.0f;
    std::vector<u16> heights(9, Terrain::kHeightMidpoint);
    heights[4] = static_cast<u16>(Terrain::kHeightMidpoint + 8192); // 2.5 m peak
    landscape.heightData = Terrain::TerrainIO::EncodeHeights(heights);

    const Entity bounds = scene.CreateEntity("Nav Bounds");
    scene.Registry().get<TransformComponent>(bounds).position = {0, 0, 0};
    auto& volume = scene.Registry().emplace<NavMeshBoundsVolumeComponent>(bounds);
    volume.boundsExtent = {1, 5, 1};
    volume.cellSize = 0.5f;
    volume.agentRadius = 0.0f;
    REQUIRE(BuildNavigation(scene));
    const auto cells = scene.Navigation().Service().DebugCells();
    REQUIRE_FALSE(cells.empty());
    float minY = cells.front().center.y, maxY = minY;
    for (const auto& cell : cells) { minY = std::min(minY, cell.center.y); maxY = std::max(maxY, cell.center.y); }
    REQUIRE(maxY > minY + 0.1f);
}

TEST_CASE("Navigation path following drives the character controller to arrival", "[navigation][scene]") {
    Scene scene;
    const Entity bounds = scene.CreateEntity("Nav Bounds");
    scene.Registry().emplace<NavMeshBoundsVolumeComponent>(bounds).boundsExtent = {10, 2, 10};
    const Entity agent = scene.CreateEntity("Agent");
    scene.Registry().get<TransformComponent>(agent).position = {-5, 0, 0};
    scene.Registry().emplace<NavigationAgentComponent>(agent).acceptanceRadius = 0.2f;
    scene.Registry().emplace<PathFollowingComponent>(agent);
    auto& movement = scene.Registry().emplace<CharacterControllerComponent>(agent);
    movement.playerControlled = true;
    REQUIRE(BuildNavigation(scene));

    SceneRunner runner;
    REQUIRE(runner.Begin(scene));
    Scene* runtime = runner.PlayScene();
    REQUIRE(runtime != nullptr);
    // Requests belong to the simulation world; derived authoring paths are not
    // serialized into PIE clones.
    REQUIRE(RequestNavigationMove(*runtime, agent, {5, 0, 0}));
    for (int i = 0; i < 200; ++i) runner.Tick(0.05);
    const auto& completed = runtime->Registry().get<NavigationAgentComponent>(agent);
    REQUIRE(completed.movementStatus == NavigationMovementStatus::Completed);
    REQUIRE(runtime->Registry().get<TransformComponent>(agent).position.x > 4.5f);
}
