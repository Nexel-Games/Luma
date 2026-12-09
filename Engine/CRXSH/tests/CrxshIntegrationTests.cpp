// CRXSH Physics Framework — engine integration tests (Catch2).
//
// Exercises the ECS <-> kernel bridge: physics components, the Play-lifecycle
// scene system (build bodies, step, write transforms back), and registration
// into the engine's component / scene-system registries.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsRegistration.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/RHI/MeshData.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/NavigationSceneSystem.h"

#include <limits>
#include "Luma/Scene/SceneSystems.h"

using namespace Luma;
using Catch::Matchers::WithinAbs;

namespace {

Entity MakeStaticGround(Scene& scene) {
    Entity e = scene.CreateEntity("Ground");
    auto& tc = scene.Registry().get<TransformComponent>(e);
    tc.position = {0.0f, 0.0f, 0.0f};
    BoxColliderComponent box;
    box.halfExtents = {10.0f, 0.5f, 10.0f};  // top surface at y = 0.5
    scene.Registry().emplace<BoxColliderComponent>(e, box);
    return e;  // no RigidBody => treated as static
}

Entity MakeDynamicSphere(Scene& scene, float y) {
    Entity e = scene.CreateEntity("Ball");
    auto& tc = scene.Registry().get<TransformComponent>(e);
    tc.position = {0.0f, y, 0.0f};
    RigidBodyComponent rb;
    rb.motionType = BodyMotionType::Dynamic;
    rb.mass = 1.0f;
    scene.Registry().emplace<RigidBodyComponent>(e, rb);
    scene.Registry().emplace<SphereColliderComponent>(e, SphereColliderComponent{0.5f, 0.5f, 0.0f, false});
    return e;
}

// A dynamic entity whose collision comes from a ProMesh box via MeshCollider.
Entity MakeDynamicProMeshBox(Scene& scene, float y) {
    Entity e = scene.CreateEntity("ProMeshBox");
    scene.Registry().get<TransformComponent>(e).position = {0.0f, y, 0.0f};
    auto& pm = scene.Registry().emplace<ProMeshComponent>(e);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                pm.mesh.positions.push_back(Math::Vec3{0.5f * sx, 0.5f * sy, 0.5f * sz});
    RigidBodyComponent rb;
    rb.motionType = BodyMotionType::Dynamic;
    rb.mass = 1.0f;
    scene.Registry().emplace<RigidBodyComponent>(e, rb);
    scene.Registry().emplace<MeshColliderComponent>(e);
    return e;
}

}  // namespace

TEST_CASE("CRXSH integration: a ProMesh mesh collider falls onto ground and rests",
          "[crxsh][integration][meshcollider]") {
    Scene scene;
    MakeStaticGround(scene);
    const Entity box = MakeDynamicProMeshBox(scene, 5.0f);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    CHECK(physics.ActiveBodyCount(scene) == 2u);  // the convex hull built a body

    const f64 dt = 1.0 / 60.0;
    for (int i = 0; i < 360; ++i) physics.FixedUpdate(scene, dt);

    const auto& tc = scene.Registry().get<TransformComponent>(box);
    // Box half 0.5 resting on ground top y=0.5 -> centre settles near y=1.0,
    // and must not sink through the floor.
    CHECK(tc.position.y < 5.0f);                        // it fell
    CHECK_THAT(tc.position.y, WithinAbs(1.0f, 0.2f));   // rests on the ground
}

namespace {
// Append an axis-aligned box (8 verts, 6 quad faces) centred at (cx,cy,cz) with
// half-size h into a ProMesh. Its faces reference only its own 8 vertices, so a
// mesh with two such boxes decomposes into two connected components.
void AddBoxComponent(ProMeshComponent& pm, float cx, float cy, float cz, float h) {
    const u32 base = static_cast<u32>(pm.mesh.positions.size());
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                pm.mesh.positions.push_back(
                    Math::Vec3{cx + h * sx, cy + h * sy, cz + h * sz});
    // Vertex index = base + (xBit<<2 | yBit<<1 | zBit), bit 0 = +, since the loop
    // emits sx=-1 then +1 (outer), sy inner, sz innermost.
    auto V = [&](int x, int y, int z) { return base + static_cast<u32>((x << 2) | (y << 1) | z); };
    auto face = [&](u32 a, u32 b, u32 c, u32 d) {
        ProMesh::MeshFace f; f.vertices = {a, b, c, d}; pm.mesh.faces.push_back(std::move(f));
    };
    face(V(0,0,0), V(0,0,1), V(0,1,1), V(0,1,0));  // -X
    face(V(1,0,0), V(1,1,0), V(1,1,1), V(1,0,1));  // +X
    face(V(0,0,0), V(1,0,0), V(1,0,1), V(0,0,1));  // -Y
    face(V(0,1,0), V(0,1,1), V(1,1,1), V(1,1,0));  // +Y
    face(V(0,0,0), V(0,1,0), V(1,1,0), V(1,0,0));  // -Z
    face(V(0,0,1), V(1,0,1), V(1,1,1), V(0,1,1));  // +Z
}
}  // namespace

TEST_CASE("CRXSH integration: a two-piece mesh collider keeps its gap open",
          "[crxsh][integration][meshcollider]") {
    // A static mesh collider made of two separate boxes with a wide gap between
    // them. A convex HULL of both boxes would span the gap and catch a ball; a
    // per-component compound leaves the gap open so the ball falls through to the
    // floor below. This proves the mesh collider decomposes into its pieces.
    Scene scene;
    MakeStaticGround(scene);  // top at y = 0.5

    Entity shelf = scene.CreateEntity("Shelf");
    scene.Registry().get<TransformComponent>(shelf).position = {0.0f, 3.0f, 0.0f};
    auto& pm = scene.Registry().emplace<ProMeshComponent>(shelf);
    AddBoxComponent(pm, -1.5f, 0.0f, 0.0f, 0.5f);  // local x in [-2,-1]
    AddBoxComponent(pm, 1.5f, 0.0f, 0.0f, 0.5f);   // local x in [ 1, 2]
    scene.Registry().emplace<MeshColliderComponent>(shelf);  // static (no RigidBody)

    const Entity ball = MakeDynamicSphere(scene, 6.0f);  // falls down the x=0 gap

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    CHECK(physics.ActiveBodyCount(scene) == 3u);  // ground + shelf + ball

    const f64 dt = 1.0 / 60.0;
    for (int i = 0; i < 360; ++i) physics.FixedUpdate(scene, dt);

    const auto& tc = scene.Registry().get<TransformComponent>(ball);
    // Through the gap and resting on the floor (centre ~0.9), NOT caught on the
    // shelf top (~3.5+). A single merged hull would stop it around y >= 3.
    CHECK(tc.position.y < 2.0f);
    CHECK_THAT(tc.position.y, WithinAbs(1.0f, 0.2f));
}

TEST_CASE("CRXSH integration: a dynamic body falls onto static ground and rests", "[crxsh][integration]") {
    Scene scene;
    MakeStaticGround(scene);
    const Entity ball = MakeDynamicSphere(scene, 5.0f);

    PhysicsSceneSystem physics;  // default gravity (0,-9.81,0)
    physics.OnPlayBegin(scene);
    CHECK(physics.ActiveBodyCount(scene) == 2u);

    const f64 dt = 1.0 / 60.0;
    for (int i = 0; i < 360; ++i) {  // 6 s: fall + settle
        physics.FixedUpdate(scene, dt);
    }

    const auto& tc = scene.Registry().get<TransformComponent>(ball);
    // Sphere (r=0.5) resting on a box whose top is at y=0.5 -> centre at y≈1.0.
    CHECK(tc.position.y < 5.0f);                 // it fell
    CHECK_THAT(tc.position.y, WithinAbs(1.0f, 0.12f));  // and settled on the ground
    CHECK_THAT(tc.position.x, WithinAbs(0.0f, 0.05f));  // straight down

    physics.OnPlayEnd(scene);
    CHECK(physics.ActiveBodyCount(scene) == 0u);
}

TEST_CASE("CRXSH integration: a static body does not move in Play", "[crxsh][integration]") {
    Scene scene;
    const Entity ground = MakeStaticGround(scene);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    for (int i = 0; i < 120; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    const auto& tc = scene.Registry().get<TransformComponent>(ground);
    CHECK_THAT(tc.position.y, WithinAbs(0.0f, 1e-4f));
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: contact events fire between colliding bodies", "[crxsh][integration]") {
    Scene scene;
    const Entity ground = MakeStaticGround(scene);
    const Entity ball = MakeDynamicSphere(scene, 3.0f);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    for (int i = 0; i < 240; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    const auto events = physics.DrainContactEvents(scene);
    bool sawEnter = false;
    for (const auto& ev : events) {
        const bool pair = (ev.a == ball && ev.b == ground) || (ev.a == ground && ev.b == ball);
        if (ev.type == PhysicsEventType::CollisionEnter && pair) sawEnter = true;
    }
    CHECK(sawEnter);
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: a trigger reports events but gives no physical response", "[crxsh][integration]") {
    Scene scene;
    // A sensor box at y=1.5 with no rigid body; a sphere falls through it.
    Entity trigger = scene.CreateEntity("Trigger");
    scene.Registry().get<TransformComponent>(trigger).position = {0.0f, 1.5f, 0.0f};
    BoxColliderComponent sensor;
    sensor.halfExtents = {2.0f, 0.5f, 2.0f};
    sensor.isTrigger = true;
    scene.Registry().emplace<BoxColliderComponent>(trigger, sensor);

    const Entity ball = MakeDynamicSphere(scene, 5.0f);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    for (int i = 0; i < 180; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    const auto events = physics.DrainContactEvents(scene);
    bool sawTrigger = false;
    for (const auto& ev : events) {
        if (ev.type == PhysicsEventType::TriggerEnter &&
            ((ev.a == ball && ev.b == trigger) || (ev.a == trigger && ev.b == ball))) {
            sawTrigger = true;
        }
    }
    CHECK(sawTrigger);
    // No physical response: the ball passed through and kept falling below the sensor.
    CHECK(scene.Registry().get<TransformComponent>(ball).position.y < 1.0f);
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: layer mask lets a body ignore geometry", "[crxsh][integration]") {
    Scene scene;
    MakeStaticGround(scene);  // ground on layer 1

    // Ball that only collides with layer 2 -> ignores the ground (layer 1).
    Entity ball = scene.CreateEntity("GhostBall");
    scene.Registry().get<TransformComponent>(ball).position = {0.0f, 3.0f, 0.0f};
    scene.Registry().emplace<RigidBodyComponent>(ball, RigidBodyComponent{});
    SphereColliderComponent sc;
    sc.radius = 0.5f;
    sc.collidesWith = 2u;  // not the ground's layer (1)
    scene.Registry().emplace<SphereColliderComponent>(ball, sc);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    for (int i = 0; i < 180; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    // It should fall straight through the ground it does not collide with.
    CHECK(scene.Registry().get<TransformComponent>(ball).position.y < 0.0f);
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: raycast into the play world returns the entity", "[crxsh][integration]") {
    Scene scene;
    MakeStaticGround(scene);
    const Entity ball = MakeDynamicSphere(scene, 2.0f);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    physics.FixedUpdate(scene, 1.0 / 60.0);  // register broadphase

    PhysicsRayHit hit;
    const bool ok = physics.Raycast(scene, {0.0f, 8.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 100.0f, hit);
    REQUIRE(ok);
    CHECK(hit.hit);
    CHECK(hit.entity == ball);  // the ball (y≈2) is above the ground
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: impulses and velocity queries reach the body", "[crxsh][integration]") {
    Scene scene;
    Entity ball = scene.CreateEntity("Projectile");
    scene.Registry().get<TransformComponent>(ball).position = {0.0f, 0.0f, 0.0f};
    RigidBodyComponent rb;
    rb.mass = 2.0f;
    rb.gravityEnabled = false;  // isolate the impulse
    scene.Registry().emplace<RigidBodyComponent>(ball, rb);
    scene.Registry().emplace<SphereColliderComponent>(ball, SphereColliderComponent{0.5f});

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);

    REQUIRE(physics.ApplyImpulse(scene, ball, {0.0f, 10.0f, 0.0f}));  // 10 N·s on 2 kg -> 5 m/s
    physics.FixedUpdate(scene, 1.0 / 60.0);

    Math::Vec3 vel{};
    REQUIRE(physics.GetLinearVelocity(scene, ball, vel));
    CHECK_THAT(vel.y, WithinAbs(5.0f, 0.2f));
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: a distance joint to the world holds a body up", "[crxsh][integration]") {
    auto runFall = [](bool withJoint) {
        Scene scene;
        Entity body = scene.CreateEntity("Hanging");
        scene.Registry().get<TransformComponent>(body).position = {0.0f, 0.0f, 0.0f};
        RigidBodyComponent rb;
        rb.mass = 1.0f;
        scene.Registry().emplace<RigidBodyComponent>(body, rb);
        scene.Registry().emplace<SphereColliderComponent>(body, SphereColliderComponent{0.5f});
        if (withJoint) {
            JointComponent jc;
            jc.kind = JointKind::Distance;
            jc.connectedEntity = "";               // world anchor
            jc.connectedAnchor = {0.0f, 5.0f, 0.0f};
            jc.localAnchor = {0.0f, 0.0f, 0.0f};
            jc.distance = 5.0f;
            jc.stiffness = 1.0f;   // kernel: 1 = fully-enforced rigid distance constraint
            jc.damping = 0.1f;
            scene.Registry().emplace<JointComponent>(body, jc);
        }
        PhysicsSceneSystem physics;
        physics.OnPlayBegin(scene);
        for (int i = 0; i < 300; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);
        const f32 y = scene.Registry().get<TransformComponent>(body).position.y;
        physics.OnPlayEnd(scene);
        return y;
    };

    const f32 free = runFall(false);     // free fall -> deeply negative after 5 s
    const f32 jointed = runFall(true);   // held near the anchor distance (~y=0)

    CHECK(free < -50.0f);                 // confirms the body really falls without the joint
    CHECK(jointed > free + 40.0f);        // the joint clearly restrains it
    CHECK(jointed > -2.0f);               // hangs ~5 m below the anchor at (0,5,0)
}

TEST_CASE("CRXSH integration: a character controller grounds and walks", "[crxsh][integration]") {
    Scene scene;
    MakeStaticGround(scene);  // top surface at y=0.5

    Entity hero = scene.CreateEntity("Hero");
    scene.Registry().get<TransformComponent>(hero).position = {0.0f, 2.0f, 0.0f};
    scene.Registry().emplace<PhysicsCharacterControllerComponent>(hero,
                                                                  PhysicsCharacterControllerComponent{});

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    REQUIRE(physics.ActiveCharacterCount(scene) == 1u);

    // Fall and settle onto the ground.
    for (int i = 0; i < 180; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);
    CHECK(physics.IsCharacterGrounded(scene, hero));
    const f32 restY = scene.Registry().get<TransformComponent>(hero).position.y;

    // Walk along +X for ~1 s.
    scene.Registry().get<PhysicsCharacterControllerComponent>(hero).moveInput = {1.0f, 0.0f, 0.0f};
    const f32 startX = scene.Registry().get<TransformComponent>(hero).position.x;
    for (int i = 0; i < 60; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    const auto& tc = scene.Registry().get<TransformComponent>(hero);
    CHECK(tc.position.x > startX + 0.3f);              // it moved forward
    CHECK_THAT(tc.position.y, WithinAbs(restY, 0.3f)); // stayed on the ground
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: a vehicle drives forward under throttle", "[crxsh][integration]") {
    Scene scene;
    MakeStaticGround(scene);  // top at y=0.5

    Entity car = scene.CreateEntity("Car");
    scene.Registry().get<TransformComponent>(car).position = {0.0f, 1.3f, 0.0f};
    RigidBodyComponent rb;
    rb.motionType = BodyMotionType::Dynamic;
    rb.mass = 1200.0f;
    scene.Registry().emplace<RigidBodyComponent>(car, rb);
    BoxColliderComponent chassis;
    chassis.halfExtents = {0.9f, 0.3f, 2.0f};
    scene.Registry().emplace<BoxColliderComponent>(car, chassis);
    scene.Registry().emplace<VehicleComponent>(car, VehicleComponent{});

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    REQUIRE(physics.ActiveVehicleCount(scene) == 1u);

    // Let the suspension settle on the ground.
    for (int i = 0; i < 90; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);
    const Math::Vec3 startPos = scene.Registry().get<TransformComponent>(car).position;

    // Full throttle for 3 s.
    scene.Registry().get<VehicleComponent>(car).throttle = 1.0f;
    for (int i = 0; i < 180; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    f32 speed = 0.0f;
    REQUIRE(physics.GetVehicleForwardSpeed(scene, car, speed));
    CHECK(std::isfinite(speed));
    CHECK(std::fabs(speed) > 2.0f);  // it's rolling

    const Math::Vec3 endPos = scene.Registry().get<TransformComponent>(car).position;
    const f32 dx = endPos.x - startPos.x;
    const f32 dz = endPos.z - startPos.z;
    CHECK(std::sqrt(dx * dx + dz * dz) > 2.0f);  // it travelled
    CHECK(endPos.y > 0.0f);                       // stayed upright (didn't sink through)
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: a pinned cloth simulates and produces a draping mesh", "[crxsh][integration]") {
    Scene scene;
    Entity flag = scene.CreateEntity("Flag");
    scene.Registry().get<TransformComponent>(flag).position = {0.0f, 5.0f, 0.0f};
    ClothComponent cloth;
    cloth.resolutionX = 12;
    cloth.resolutionZ = 12;
    cloth.orientation = 0;        // horizontal sheet
    cloth.pinTopEdge = false;
    cloth.pinCornersOnly = true;  // held at the corners; the middle sags
    cloth.groundCollision = false;
    scene.Registry().emplace<ClothComponent>(flag, cloth);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    REQUIRE(physics.ActiveClothCount(scene) == 1u);

    auto lowestY = [](const MeshData& m) {
        f32 lo = std::numeric_limits<f32>::max();
        for (const auto& v : m.vertices) lo = std::min(lo, v.position.y);
        return lo;
    };

    MeshData initial;
    REQUIRE(physics.GetClothRenderMesh(scene, flag, initial));
    REQUIRE(initial.vertices.size() > 100u);     // a real grid of particles
    REQUIRE(initial.indices.size() >= 3u);
    const f32 startLow = lowestY(initial);

    for (int i = 0; i < 150; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    MeshData draped;
    REQUIRE(physics.GetClothRenderMesh(scene, flag, draped));
    CHECK(draped.vertices.size() == initial.vertices.size());  // topology stable
    // The unpinned lower edge fell under gravity: the sheet is lower than at rest.
    CHECK(lowestY(draped) < startLow - 0.1f);
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: a soft body falls, deforms and produces a surface mesh", "[crxsh][integration]") {
    Scene scene;
    Entity jello = scene.CreateEntity("Jello");
    scene.Registry().get<TransformComponent>(jello).position = {0.0f, 3.0f, 0.0f};
    SoftBodyComponent sb;
    sb.groundCollision = true;
    sb.groundY = 0.0f;
    scene.Registry().emplace<SoftBodyComponent>(jello, sb);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    REQUIRE(physics.ActiveSoftBodyCount(scene) == 1u);

    auto lowestY = [](const MeshData& m) {
        f32 lo = std::numeric_limits<f32>::max();
        for (const auto& v : m.vertices) lo = std::min(lo, v.position.y);
        return lo;
    };

    MeshData initial;
    REQUIRE(physics.GetSoftBodyRenderMesh(scene, jello, initial));
    REQUIRE(initial.vertices.size() >= 8u);
    REQUIRE(initial.indices.size() >= 3u);
    const f32 startLow = lowestY(initial);

    for (int i = 0; i < 180; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    MeshData settled;
    REQUIRE(physics.GetSoftBodyRenderMesh(scene, jello, settled));
    CHECK(settled.vertices.size() == initial.vertices.size());  // topology stable
    CHECK(lowestY(settled) < startLow - 0.5f);                   // it fell toward the ground
    CHECK(lowestY(settled) > -0.5f);                             // ground collision caught it
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: components register and round-trip", "[crxsh][integration]") {
    ComponentRegistry components;
    SceneSystemRegistry systems;

    RegistrationSet set = RegisterCrxshPhysics(components, systems);
    REQUIRE_FALSE(set.Empty());

    REQUIRE(components.Find("RigidBody") != nullptr);
    REQUIRE(components.Find("BoxCollider") != nullptr);
    REQUIRE(components.Find("SphereCollider") != nullptr);
    REQUIRE(components.Find("CapsuleCollider") != nullptr);
    CHECK(systems.Contains("CRXSH.Physics"));

    // Reflection-driven serialization round-trips a RigidBody through the desc.
    const ComponentDesc* rbDesc = components.Find("RigidBody");
    REQUIRE(rbDesc != nullptr);

    Scene scene;
    const Entity e = scene.CreateEntity("Body");
    RigidBodyComponent original;
    original.motionType = BodyMotionType::Kinematic;
    original.mass = 7.5f;
    original.linearDamping = 0.25f;
    scene.Registry().emplace<RigidBodyComponent>(e, original);

    SerialValue payload;
    rbDesc->write(scene, e, payload);

    Scene scene2;
    const Entity e2 = scene2.CreateEntity("Body2");
    rbDesc->read(scene2, e2, payload);
    const auto& restored = scene2.Registry().get<RigidBodyComponent>(e2);

    CHECK(restored.motionType == BodyMotionType::Kinematic);
    CHECK_THAT(restored.mass, WithinAbs(7.5f, 1e-5f));
    CHECK_THAT(restored.linearDamping, WithinAbs(0.25f, 1e-5f));
}

TEST_CASE("CRXSH integration: static collider geometry blocks play-world navigation", "[crxsh][integration][navigation]") {
    Scene scene;
    const Entity bounds = scene.CreateEntity("Navigation Bounds");
    scene.Registry().emplace<NavMeshBoundsVolumeComponent>(bounds).boundsExtent = {5.0f, 2.0f, 5.0f};
    const Entity wall = scene.CreateEntity("Wall");
    BoxColliderComponent wallCollider;
    wallCollider.halfExtents = {0.25f, 1.5f, 5.0f};
    scene.Registry().emplace<BoxColliderComponent>(wall, wallCollider);

    // Scene cloning uses the engine's process-wide registry, as runtime does.
    // Keep this registration set alive for the play session.
    RegistrationSet registrations = RegisterCrxshPhysics();
    REQUIRE(SceneSystems().Contains("CRXSH.NavigationGeometry"));
    SceneRunner runner;
    REQUIRE(runner.Begin(scene));
    Scene* runtime = runner.PlayScene();
    REQUIRE(runtime != nullptr);
    REQUIRE(runtime->Navigation().Service().IsBuilt());
    REQUIRE_FALSE(runtime->Navigation().Service().IsReachable({-4, 0, 0}, {4, 0, 0}));
}

// ---- Terrain collider (landscape height field) ----
#include <cmath>

#include "Luma/Terrain/TerrainData.h"
#include "Luma/Terrain/TerrainIO.h"

namespace {

// 15 x 15 vertex landscape (2 x 2 components of 7 quads, 1 m), centred on its
// actor, with heights from `height(x, z)` (local metres).
template <class F>
Entity MakeLandscape(Scene& scene, const Math::Vec3& position, F&& height) {
    Entity e = scene.CreateEntity("Landscape");
    scene.Registry().get<TransformComponent>(e).position = position;
    LandscapeComponent ls;
    ls.sectionSize = 7;
    ls.componentsX = 2;
    ls.componentsY = 2;
    ls.quadSize = 1.0f;
    ls.heightScale = 64.0f;
    const Terrain::TerrainConfig cfg{ls.sectionSize, ls.componentsX, ls.componentsY, ls.quadSize, ls.heightScale};
    Terrain::TerrainData terrain(cfg);
    for (u32 z = 0; z < cfg.VertsY(); ++z)
        for (u32 x = 0; x < cfg.VertsX(); ++x)
            terrain.SetWorldHeight(x, z, height(static_cast<f32>(x) - 7.0f, static_cast<f32>(z) - 7.0f));
    ls.heightData = Terrain::TerrainIO::EncodeHeights(terrain.Heights());
    scene.Registry().emplace<LandscapeComponent>(e, ls);
    scene.Registry().emplace<TerrainColliderComponent>(e);
    return e;
}

}  // namespace

TEST_CASE("CRXSH integration: bodies rest on a landscape's terrain collider", "[crxsh][integration][terrain]") {
    Scene scene;
    // Raised terrain at y = 3 (actor at y = 1, heights 2), with a 1 m bump.
    MakeLandscape(scene, {0.0f, 1.0f, 0.0f}, [](f32 x, f32 z) {
        return 2.0f + ((std::abs(x - 4.0f) < 1.5f && std::abs(z) < 1.5f) ? 1.0f : 0.0f);
    });
    const Entity ball = MakeDynamicSphere(scene, 8.0f);  // over flat ground at x = 0
    Entity crate = scene.CreateEntity("Crate");
    scene.Registry().get<TransformComponent>(crate).position = {-3.0f, 9.0f, 2.0f};
    RigidBodyComponent rb;
    rb.motionType = BodyMotionType::Dynamic;
    rb.mass = 2.0f;
    scene.Registry().emplace<RigidBodyComponent>(crate, rb);
    BoxColliderComponent box;
    box.halfExtents = {0.5f, 0.5f, 0.5f};
    scene.Registry().emplace<BoxColliderComponent>(crate, box);

    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    CHECK(physics.ActiveBodyCount(scene) == 3u);  // the landscape is a static body
    for (int i = 0; i < 360; ++i) physics.FixedUpdate(scene, 1.0 / 60.0);

    const auto& b = scene.Registry().get<TransformComponent>(ball);
    CHECK_THAT(b.position.y, WithinAbs(3.5f, 0.12f));  // terrain 3 + radius 0.5
    const auto& c = scene.Registry().get<TransformComponent>(crate);
    CHECK_THAT(c.position.y, WithinAbs(3.5f, 0.12f));  // terrain 3 + half height 0.5

    // The terrain answers raycasts (character grounding, picking), the bump included.
    PhysicsRayHit hit;
    REQUIRE(physics.Raycast(scene, {4.0f, 20.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 100.0f, hit));
    CHECK_THAT(hit.point.y, WithinAbs(4.0f, 0.05f));
    CHECK_THAT(hit.normal.y, WithinAbs(1.0f, 0.05f));
    physics.OnPlayEnd(scene);
}

TEST_CASE("CRXSH integration: a sphere rolls down a terrain slope without falling through",
          "[crxsh][integration][terrain]") {
    Scene scene;
    // Slope falling towards +x (0.3 m per m).
    MakeLandscape(scene, {0.0f, 0.0f, 0.0f}, [](f32 x, f32) { return 4.0f - 0.3f * x; });
    const Entity ball = MakeDynamicSphere(scene, 7.0f);
    PhysicsSceneSystem physics;
    physics.OnPlayBegin(scene);
    for (int i = 0; i < 90; ++i) {
        physics.FixedUpdate(scene, 1.0 / 60.0);
        const auto& t = scene.Registry().get<TransformComponent>(ball);
        if (std::abs(t.position.x) < 6.0f) {
            const f32 ground = 4.0f - 0.3f * t.position.x;
            CHECK(t.position.y > ground + 0.3f);  // never sinks into the terrain
        }
    }
    CHECK(scene.Registry().get<TransformComponent>(ball).position.x > 0.2f);  // rolled downhill
    physics.OnPlayEnd(scene);
}
