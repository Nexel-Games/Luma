#include <cmath>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsFluidColliders.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

using namespace Luma;
using Catch::Approx;

namespace {
Entity Add(Scene& scene, const char* name, Math::Vec3 position, Math::Vec3 rotation = {},
           Math::Vec3 scale = {1, 1, 1}) {
    const Entity e = scene.CreateEntity(name);
    TransformComponent tf;
    tf.position = position;
    tf.rotationEuler = rotation;
    tf.scale = scale;
    scene.Registry().emplace_or_replace<TransformComponent>(e, tf);
    return e;
}
}  // namespace

TEST_CASE("Fluid colliders export overlapping solid shapes in world space",
          "[crxsh][fluid][collision]") {
    Scene scene;
    const Math::Vec3 lo{-2, 0, -2}, hi{2, 4, 2};

    // Scaled, rotated box inside the domain.
    Entity box = Add(scene, "Box", {0, 1, 0}, {0, 90, 0}, {2, 1, -3});
    scene.Registry().emplace<BoxColliderComponent>(box);
    // Sphere whose surface reaches into the domain from outside.
    Entity sphere = Add(scene, "Sphere", {0, 5, 0}, {}, {3, 1, 1});
    scene.Registry().emplace<SphereColliderComponent>(sphere);  // r 0.5 * max|scale| = 1.5
    // A trigger and a far-away shape are not exported.
    Entity trigger = Add(scene, "Trigger", {0, 1, 0});
    scene.Registry().emplace<BoxColliderComponent>(trigger).isTrigger = true;
    Entity far = Add(scene, "Far", {50, 1, 0});
    scene.Registry().emplace<BoxColliderComponent>(far);
    // Character capsule (height 1.8, radius 0.35).
    Entity hero = Add(scene, "Hero", {1, 1, 1});
    scene.Registry().emplace<PhysicsCharacterControllerComponent>(hero);

    std::vector<FluidCollider> out;
    REQUIRE(CollectFluidColliders(scene, lo, hi, out) == 3);

    const FluidCollider* b = nullptr;
    const FluidCollider* s = nullptr;
    const FluidCollider* c = nullptr;
    for (const auto& collider : out) {
        const auto kind = static_cast<u32>(collider.centerKind.w);
        if (kind == FluidCollider::Box) b = &collider;
        if (kind == FluidCollider::Sphere) s = &collider;
        if (kind == FluidCollider::Capsule) c = &collider;
    }
    REQUIRE(b);
    REQUIRE(s);
    REQUIRE(c);
    // |scale| applied to half extents; axes are unit and rotated 90 deg about Y.
    CHECK(b->axisX.w == Approx(1.0f));
    CHECK(b->axisY.w == Approx(0.5f));
    CHECK(b->axisZ.w == Approx(1.5f));
    CHECK(b->axisX.z == Approx(-1.0f).margin(1e-5));
    CHECK(std::abs(b->axisZ.x) == Approx(1.0f).margin(1e-5));  // sign follows the negative scale
    CHECK(s->velocityRadius.w == Approx(1.5f));
    CHECK(c->axisY.w == Approx(0.9f - 0.35f));
    CHECK(c->velocityRadius.w == Approx(0.35f));
}
