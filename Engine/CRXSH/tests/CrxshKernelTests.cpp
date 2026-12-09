// CRXSH Physics Framework — engine-native focused kernel tests (Catch2).
//
// These run as part of the default Luma test flow and exercise the migrated
// CRXSH kernel through its public PhysicsWorld API. The broader, original SDK
// suite is preserved under tests/unit/ (GoogleTest, opt-in).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Luma/CRXSH/Core/PhysicsWorld.hpp>

#include <cmath>

using namespace Luma::CRXSH;
using Catch::Matchers::WithinAbs;

namespace {

RigidBodyDesc makeDynamic(const Math::Vec3& pos, Real mass = 1.0f) {
    RigidBodyDesc d;
    d.transform = Math::Transform{pos, Math::Quat::identity()};
    d.motionType = MotionType::Dynamic;
    d.mass = mass;
    d.angularDamping = 0.0f;
    return d;
}

} // namespace

TEST_CASE("CRXSH: body handle lifecycle and stale rejection", "[crxsh][core]") {
    PhysicsWorld world;

    auto created = world.createBody(makeDynamic(Math::Vec3::zero()));
    REQUIRE(created.isSuccess());
    const BodyHandle handle = created.value();

    CHECK(world.isBodyValid(handle));
    CHECK(world.getActiveBodyCount() == 1u);

    REQUIRE(world.destroyBody(handle) == ResultStatus::Success);
    CHECK_FALSE(world.isBodyValid(handle));
    CHECK(world.getActiveBodyCount() == 0u);

    // A new body may reuse the slot, but the old generation-stamped handle
    // must never resolve again.
    auto reused = world.createBody(makeDynamic(Math::Vec3::zero()));
    REQUIRE(reused.isSuccess());
    CHECK_FALSE(world.isBodyValid(handle));
}

TEST_CASE("CRXSH: gravity integrates a free-falling body downward", "[crxsh][dynamics]") {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.enableSleeping = false;
    PhysicsWorld world{desc};

    auto body = world.createBody(makeDynamic(Math::Vec3{0.0f, 10.0f, 0.0f}));
    REQUIRE(body.isSuccess());
    const BodyHandle h = body.value();

    // One simulated second at the world's fixed step.
    const Real fixed = world.getDesc().fixedDeltaTime;
    const int steps = static_cast<int>(std::lround(1.0f / fixed));
    for (int i = 0; i < steps; ++i) {
        world.step(fixed);
    }

    const auto vel = world.getBodyLinearVelocity(h);
    REQUIRE(vel.isSuccess());
    // Semi-implicit Euler: v ≈ -g·t after ~1 s.
    CHECK_THAT(vel.value().y, WithinAbs(-9.81f, 0.2f));

    const auto xf = world.getBodyTransform(h);
    REQUIRE(xf.isSuccess());
    CHECK(xf.value().position.y < 10.0f);       // it fell
    CHECK(xf.value().position.y > 3.0f);         // but not implausibly far in 1 s
}

TEST_CASE("CRXSH: static bodies do not fall under gravity", "[crxsh][dynamics]") {
    PhysicsWorld world;
    RigidBodyDesc d;
    d.transform = Math::Transform{Math::Vec3{0.0f, 2.0f, 0.0f}, Math::Quat::identity()};
    d.motionType = MotionType::Static;
    auto body = world.createBody(d);
    REQUIRE(body.isSuccess());

    for (int i = 0; i < 60; ++i) {
        world.step(world.getDesc().fixedDeltaTime);
    }

    const auto xf = world.getBodyTransform(body.value());
    REQUIRE(xf.isSuccess());
    CHECK_THAT(xf.value().position.y, WithinAbs(2.0f, 1e-4f));
}

TEST_CASE("CRXSH: raycast hits a sphere collider from above", "[crxsh][queries]") {
    PhysicsWorld world;

    RigidBodyDesc d;
    d.motionType = MotionType::Static;
    d.transform = Math::Transform{Math::Vec3::zero(), Math::Quat::identity()};
    auto body = world.createBody(d);
    REQUIRE(body.isSuccess());

    Collision::ColliderDesc collider;
    collider.shape = Collision::SphereShape{0.5f};
    REQUIRE(world.setBodyCollider(body.value(), collider) == ResultStatus::Success);

    // Let the broadphase register the collider.
    world.step(world.getDesc().fixedDeltaTime);

    Queries::Ray ray;
    ray.origin = Math::Vec3{0.0f, 5.0f, 0.0f};
    ray.direction = Math::Vec3{0.0f, -1.0f, 0.0f};
    ray.maxDistance = 100.0f;

    Queries::RaycastHit hit;
    REQUIRE(world.raycast(ray, hit));
    CHECK(hit.hasHit);
    CHECK(hit.bodyHandle == body.value());
    // Sphere top is at y=0.5, so the hit is ~4.5 m down the ray.
    CHECK_THAT(hit.distance, WithinAbs(4.5f, 0.05f));
    CHECK_THAT(hit.position.y, WithinAbs(0.5f, 0.05f));
}

namespace {
// A convex hull of a box (8 corners) in local space.
Collision::ConvexShape convexBox(Real hx, Real hy, Real hz) {
    Collision::ConvexShape c;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                c.points.push_back(Math::Vec3{hx * sx, hy * sy, hz * sz});
    return c;
}
} // namespace

TEST_CASE("CRXSH: a dynamic convex body rests on a static floor", "[crxsh][collision][convex]") {
    PhysicsWorld world;

    // Static box floor: top surface at y = 0.
    RigidBodyDesc floorDesc;
    floorDesc.motionType = MotionType::Static;
    floorDesc.transform = Math::Transform{Math::Vec3{0.0f, -0.5f, 0.0f}, Math::Quat::identity()};
    auto floor = world.createBody(floorDesc);
    REQUIRE(floor.isSuccess());
    Collision::ColliderDesc floorCol;
    floorCol.shape = Collision::BoxShape{Math::Vec3{5.0f, 0.5f, 5.0f}};
    REQUIRE(world.setBodyCollider(floor.value(), floorCol) == ResultStatus::Success);

    // Dynamic convex cube (half 0.5) dropped from y = 3.
    auto cube = world.createBody(makeDynamic(Math::Vec3{0.0f, 3.0f, 0.0f}));
    REQUIRE(cube.isSuccess());
    Collision::ColliderDesc cubeCol;
    cubeCol.shape = convexBox(0.5f, 0.5f, 0.5f);
    cubeCol.restitution = 0.0f;
    REQUIRE(world.setBodyCollider(cube.value(), cubeCol) == ResultStatus::Success);

    const Real fixed = world.getDesc().fixedDeltaTime;
    const int steps = static_cast<int>(std::lround(3.0f / fixed));
    for (int i = 0; i < steps; ++i) world.step(fixed);

    const auto xf = world.getBodyTransform(cube.value());
    REQUIRE(xf.isSuccess());
    // It must settle on the floor (centre near y = 0.5), not sink through it.
    CHECK(xf.value().position.y > 0.3f);
    CHECK(xf.value().position.y < 0.8f);
}

TEST_CASE("CRXSH: raycast hits a convex collider from above", "[crxsh][queries][convex]") {
    PhysicsWorld world;

    RigidBodyDesc d;
    d.motionType = MotionType::Static;
    d.transform = Math::Transform{Math::Vec3::zero(), Math::Quat::identity()};
    auto body = world.createBody(d);
    REQUIRE(body.isSuccess());

    Collision::ColliderDesc collider;
    collider.shape = convexBox(0.5f, 0.5f, 0.5f);  // top at y = 0.5
    REQUIRE(world.setBodyCollider(body.value(), collider) == ResultStatus::Success);
    world.step(world.getDesc().fixedDeltaTime);

    Queries::Ray ray;
    ray.origin = Math::Vec3{0.0f, 5.0f, 0.0f};
    ray.direction = Math::Vec3{0.0f, -1.0f, 0.0f};
    ray.maxDistance = 100.0f;

    Queries::RaycastHit hit;
    REQUIRE(world.raycast(ray, hit));
    CHECK(hit.hasHit);
    CHECK(hit.bodyHandle == body.value());
    CHECK_THAT(hit.distance, WithinAbs(4.5f, 0.1f));
}
