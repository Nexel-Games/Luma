#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/CRXSH/Body.h"
#include "Luma/CRXSH/Collision.h"
#include "Luma/CRXSH/PhysicsSystem.h"
#include "Luma/CRXSH/Shapes.h"
#include "Luma/CRXSH/World.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSystems.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::CRXSH;

namespace {

RigidBody MakeBox(const Vec3& he, const Vec3& pos, BodyType type, f32 mass = 1.0f) {
    RigidBody b;
    b.type = type;
    b.collider.type = ShapeType::Box;
    b.collider.halfExtents = he;
    b.position = pos;
    b.FinalizeMass(mass);
    return b;
}

RigidBody MakeSphere(f32 r, const Vec3& pos, BodyType type, f32 mass = 1.0f) {
    RigidBody b;
    b.type = type;
    b.collider.type = ShapeType::Sphere;
    b.collider.radius = r;
    b.position = pos;
    b.FinalizeMass(mass);
    return b;
}

}  // namespace

// --- Geometry helpers ---------------------------------------------------------

TEST_CASE("Closest point on a segment clamps to the endpoints", "[crxsh][geometry]") {
    Vec3 a{0, 0, 0}, b{2, 0, 0};
    REQUIRE(ClosestPointOnSegment(Vec3{1, 1, 0}, a, b).x == Approx(1.0f));
    REQUIRE(ClosestPointOnSegment(Vec3{-5, 0, 0}, a, b).x == Approx(0.0f));
    REQUIRE(ClosestPointOnSegment(Vec3{9, 0, 0}, a, b).x == Approx(2.0f));
}

TEST_CASE("Closest points between two skew segments", "[crxsh][geometry]") {
    Vec3 c1, c2;
    f32 d2 = ClosestPointsBetweenSegments(Vec3{-1, 0, 0}, Vec3{1, 0, 0}, Vec3{0, 1, -1},
                                          Vec3{0, 1, 1}, c1, c2);
    REQUIRE(d2 == Approx(1.0f));  // separation of 1 along Y
    REQUIRE(c1.x == Approx(0.0f));
    REQUIRE(c2.y == Approx(1.0f));
    REQUIRE(c2.z == Approx(0.0f));
}

// --- Inertia tensors ----------------------------------------------------------

TEST_CASE("Box inertia matches the analytic tensor", "[crxsh][inertia]") {
    Collider box;
    box.type = ShapeType::Box;
    box.halfExtents = Vec3{1, 1, 1};  // a 2x2x2 cube
    Vec3 i = box.InertiaDiagonal(6.0f);
    // (1/12) m (a^2 + b^2) = (1/12)*6*(4+4) = 4
    REQUIRE(i.x == Approx(4.0f));
    REQUIRE(i.y == Approx(4.0f));
    REQUIRE(i.z == Approx(4.0f));
}

TEST_CASE("Sphere inertia matches (2/5) m r^2", "[crxsh][inertia]") {
    Collider s;
    s.type = ShapeType::Sphere;
    s.radius = 2.0f;
    Vec3 i = s.InertiaDiagonal(5.0f);
    REQUIRE(i.x == Approx(0.4f * 5.0f * 4.0f));  // 8
}

// --- Narrowphase --------------------------------------------------------------

TEST_CASE("Sphere-sphere overlap and separation", "[crxsh][collision]") {
    RigidBody a = MakeSphere(1.0f, Vec3{0, 0, 0}, BodyType::Dynamic);
    RigidBody b = MakeSphere(1.0f, Vec3{1.5f, 0, 0}, BodyType::Dynamic);
    Manifold m;
    REQUIRE(Collide(a, b, m));
    REQUIRE(m.count == 1);
    REQUIRE(m.normal.x == Approx(1.0f));  // A -> B along +X
    REQUIRE(m.points[0].penetration == Approx(0.5f));

    RigidBody c = MakeSphere(1.0f, Vec3{3.0f, 0, 0}, BodyType::Dynamic);
    Manifold m2;
    REQUIRE_FALSE(Collide(a, c, m2));
}

TEST_CASE("Sphere resting on a box reports an upward normal", "[crxsh][collision]") {
    RigidBody ground = MakeBox(Vec3{5, 0.5f, 5}, Vec3{0, 0, 0}, BodyType::Static);
    RigidBody ball = MakeSphere(1.0f, Vec3{0, 1.4f, 0}, BodyType::Dynamic);
    Manifold m;
    REQUIRE(Collide(ball, ground, m));
    // Normal A(ball) -> B(ground) points down; penetration = 1.4-0.5-1.0 = 0.1.
    REQUIRE(m.normal.y == Approx(-1.0f).margin(1e-3f));
    REQUIRE(m.points[0].penetration == Approx(0.1f).margin(1e-3f));
}

TEST_CASE("Box-box resting produces a multi-point manifold", "[crxsh][collision]") {
    RigidBody ground = MakeBox(Vec3{5, 0.5f, 5}, Vec3{0, 0, 0}, BodyType::Static);
    RigidBody box = MakeBox(Vec3{0.5f, 0.5f, 0.5f}, Vec3{0, 0.95f, 0}, BodyType::Dynamic);
    Manifold m;
    REQUIRE(Collide(box, ground, m));
    REQUIRE(m.count >= 2);                       // a face contact, not a point
    REQUIRE(m.normal.y == Approx(-1.0f).margin(1e-2f));  // box -> ground is down
    for (i32 k = 0; k < m.count; ++k) REQUIRE(m.points[k].penetration > 0.0f);
}

TEST_CASE("GJK detects overlap of two oriented boxes", "[crxsh][gjk]") {
    RigidBody a = MakeBox(Vec3{1, 1, 1}, Vec3{0, 0, 0}, BodyType::Dynamic);
    RigidBody b = MakeBox(Vec3{1, 1, 1}, Vec3{1.5f, 0, 0}, BodyType::Dynamic);
    REQUIRE(GjkIntersect(a, b));
    RigidBody c = MakeBox(Vec3{1, 1, 1}, Vec3{3.0f, 0, 0}, BodyType::Dynamic);
    REQUIRE_FALSE(GjkIntersect(a, c));
}

TEST_CASE("Convex hull collision via GJK/EPA", "[crxsh][gjk]") {
    RigidBody a = MakeBox(Vec3{1, 1, 1}, Vec3{0, 0, 0}, BodyType::Dynamic);
    a.collider.type = ShapeType::Convex;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                a.collider.points.push_back(
                    Vec3{static_cast<f32>(sx), static_cast<f32>(sy), static_cast<f32>(sz)});
    RigidBody b = a;
    b.position = Vec3{1.5f, 0, 0};
    Manifold m;
    REQUIRE(Collide(a, b, m));
    REQUIRE(m.count >= 1);
    REQUIRE(m.points[0].penetration == Approx(0.5f).margin(0.05f));
}

// --- Solver / world integration ----------------------------------------------

TEST_CASE("A dynamic box falls under gravity and rests on a static box",
          "[crxsh][world][solver]") {
    World world;
    world.AddBody(MakeBox(Vec3{10, 0.5f, 10}, Vec3{0, 0, 0}, BodyType::Static));
    BodyId boxId = world.AddBody(MakeBox(Vec3{0.5f, 0.5f, 0.5f}, Vec3{0, 5, 0}, BodyType::Dynamic));

    const f32 dt = 1.0f / 60.0f;
    for (int i = 0; i < 600; ++i) world.Step(dt);  // 10 seconds

    const RigidBody& box = world.Body(boxId);
    // Rests with its center one half-extent above the ground top (y = 0.5).
    REQUIRE(box.position.y == Approx(1.0f).margin(0.05f));
    REQUIRE(std::abs(box.linearVelocity.y) < 0.1f);
    REQUIRE(box.position.y > 0.9f);  // never tunneled through
}

TEST_CASE("Gravity-free body is undisturbed with no contacts", "[crxsh][world]") {
    World world;
    RigidBody b = MakeSphere(0.5f, Vec3{0, 0, 0}, BodyType::Dynamic);
    b.useGravity = false;
    BodyId id = world.AddBody(b);
    for (int i = 0; i < 100; ++i) world.Step(1.0f / 60.0f);
    REQUIRE(world.Body(id).position.y == Approx(0.0f).margin(1e-4f));
}

TEST_CASE("Restitution makes a body bounce back upward", "[crxsh][world][solver]") {
    World world;
    world.Params().enableSleeping = false;
    world.AddBody(MakeBox(Vec3{10, 0.5f, 10}, Vec3{0, 0, 0}, BodyType::Static));
    RigidBody ball = MakeSphere(0.5f, Vec3{0, 3, 0}, BodyType::Dynamic);
    ball.restitution = 0.8f;
    BodyId id = world.AddBody(ball);
    bool bounced = false;
    for (int i = 0; i < 300; ++i) {
        world.Step(1.0f / 60.0f);
        if (world.Body(id).linearVelocity.y > 0.5f) bounced = true;  // moving back up
    }
    REQUIRE(bounced);
}

// --- Bridge: physics scene system end-to-end ----------------------------------

TEST_CASE("Physics scene system drops a box onto static ground in Play",
          "[crxsh][bridge]") {
    SceneSystemRegistry registry;
    RegistrationToken token = RegisterCrxshPhysics(registry);
    REQUIRE(registry.Size() == 1);

    Scene authoring;
    Entity ground = authoring.CreateEntity("Ground");
    {
        auto& t = authoring.Registry().get<TransformComponent>(ground);
        t.position = Vec3{0, 0, 0};
        ColliderComponent c;
        c.shape = ColliderShape::Box;
        c.halfExtents = Vec3{10, 0.5f, 10};
        authoring.Registry().emplace<ColliderComponent>(ground, c);
    }
    Entity box = authoring.CreateEntity("FallingBox");
    {
        auto& t = authoring.Registry().get<TransformComponent>(box);
        t.position = Vec3{0, 5, 0};
        ColliderComponent c;
        c.shape = ColliderShape::Box;
        c.halfExtents = Vec3{0.5f, 0.5f, 0.5f};
        authoring.Registry().emplace<ColliderComponent>(box, c);
        RigidBodyComponent rb;
        rb.bodyType = PhysicsBodyType::Dynamic;
        rb.mass = 1.0f;
        authoring.Registry().emplace<RigidBodyComponent>(box, rb);
    }

    SceneRunner runner(registry);
    std::string err;
    REQUIRE(runner.Begin(authoring, {}, &err));
    for (int i = 0; i < 600; ++i) runner.Tick(1.0f / 60.0f);

    Scene* play = runner.PlayScene();
    REQUIRE(play != nullptr);
    // Find the falling box in the cloned play scene by name.
    Entity playBox = kNullEntity;
    for (auto [e, name] : play->Registry().view<NameComponent>().each()) {
        if (name.name == "FallingBox") playBox = e;
    }
    REQUIRE(playBox != kNullEntity);
    const auto& t = play->Registry().get<TransformComponent>(playBox);
    REQUIRE(t.position.y == Approx(1.0f).margin(0.1f));
    REQUIRE(t.position.y > 0.9f);
}
