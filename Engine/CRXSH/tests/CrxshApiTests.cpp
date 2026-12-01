// CRXSH Physics Framework — Unified Engine API tests (Catch2).
//
// Drives physics through Luma::API::PhysicsApi over an ApiContext, the same
// surface gameplay (C++, Lua, XGraph) uses.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "Luma/API/Context.h"
#include "Luma/CRXSH/Engine/PhysicsApi.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

using namespace Luma;
using Catch::Matchers::WithinAbs;

TEST_CASE("CRXSH API: raycast returns the hit entity", "[crxsh][api]") {
    Scene scene;
    Entity ground = scene.CreateEntity("Ground");
    BoxColliderComponent gc;
    gc.halfExtents = {10.0f, 0.5f, 10.0f};
    scene.Registry().emplace<BoxColliderComponent>(ground, gc);

    Entity ball = scene.CreateEntity("Ball");
    scene.Registry().get<TransformComponent>(ball).position = {0.0f, 2.0f, 0.0f};
    scene.Registry().emplace<RigidBodyComponent>(ball, RigidBodyComponent{});
    scene.Registry().emplace<SphereColliderComponent>(ball, SphereColliderComponent{0.5f});

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    physics.FixedUpdate(scene, 1.0 / 60.0);

    API::ApiContext ctx(scene, API::Environment::PlayInEditor);
    auto hit = API::PhysicsApi::Raycast(ctx, {0.0f, 8.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 100.0f);
    REQUIRE(hit.Ok());
    CHECK(hit.Value().hit);
    CHECK(hit.Value().entity == ball);

    // A ray into empty space reports NotFound, not a crash.
    auto miss = API::PhysicsApi::Raycast(ctx, {100.0f, 8.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 1.0f);
    CHECK_FALSE(miss.Ok());
    CHECK(miss.GetStatus() == API::Status::NotFound);

    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH API: impulse and velocity query round-trip", "[crxsh][api]") {
    Scene scene;
    Entity ball = scene.CreateEntity("Projectile");
    RigidBodyComponent rb;
    rb.mass = 2.0f;
    rb.gravityEnabled = false;
    scene.Registry().emplace<RigidBodyComponent>(ball, rb);
    scene.Registry().emplace<SphereColliderComponent>(ball, SphereColliderComponent{0.5f});

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);

    API::ApiContext ctx(scene, API::Environment::PlayInEditor);
    const API::EntityHandle h = ctx.Handle(ball);

    REQUIRE(API::PhysicsApi::ApplyImpulse(ctx, h, {0.0f, 10.0f, 0.0f}).Ok());  // 10 N·s / 2 kg = 5 m/s
    physics.FixedUpdate(scene, 1.0 / 60.0);

    auto vel = API::PhysicsApi::GetLinearVelocity(ctx, h);
    REQUIRE(vel.Ok());
    CHECK_THAT(vel.Value().y, WithinAbs(5.0f, 0.2f));

    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH API: calls fail cleanly with no active simulation", "[crxsh][api]") {
    Scene scene;
    scene.CreateEntity("Lonely");
    API::ApiContext ctx(scene, API::Environment::PlayInEditor);

    auto hit = API::PhysicsApi::Raycast(ctx, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 10.0f);
    REQUIRE_FALSE(hit.Ok());
    CHECK(hit.GetStatus() == API::Status::ResourceUnavailable);
}
