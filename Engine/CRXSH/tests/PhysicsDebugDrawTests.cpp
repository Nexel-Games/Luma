#include <catch2/catch_test_macros.hpp>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsDebugDraw.h"
#include "Luma/RHI/DebugDraw.h"
#include "Luma/Scene/Scene.h"

using namespace Luma;

TEST_CASE("CRXSH debug draw emits every supported collision shape", "[crxsh][debugdraw]") {
    Scene scene;
    scene.Registry().emplace<BoxColliderComponent>(scene.CreateEntity("Box"));
    scene.Registry().emplace<SphereColliderComponent>(scene.CreateEntity("Sphere"));
    scene.Registry().emplace<CapsuleColliderComponent>(scene.CreateEntity("Capsule"));
    const Entity character = scene.CreateEntity("Character");
    scene.Registry().emplace<PhysicsCharacterControllerComponent>(character);

    DebugDraw debug;
    DrawPhysicsColliders(scene, debug);
    CHECK(debug.Lines(DebugDraw::Mode::DepthTested).size() > 100);
    CHECK(debug.Lines(DebugDraw::Mode::Overlay).empty());
}

TEST_CASE("CRXSH debug draw shows authoring cloth points and edges", "[crxsh][debugdraw]") {
    Scene scene;
    const Entity cloth = scene.CreateEntity("Cloth");
    ClothComponent component;
    component.resolutionX = 4;
    component.resolutionZ = 3;
    scene.Registry().emplace<ClothComponent>(cloth, component);

    DebugDraw debug;
    DrawPhysicsDeformables(scene, debug);
    // 12 point crosses (6 vertices each) plus 17 grid edges (2 vertices each).
    CHECK(debug.Lines(DebugDraw::Mode::DepthTested).size() == 106);
}
