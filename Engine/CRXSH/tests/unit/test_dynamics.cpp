#include <gtest/gtest.h>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Dynamics/Inertia.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Dynamics;
using namespace Luma::CRXSH::Collision;

TEST(DynamicsInertiaTest, BoxAndSphereMoments) {
    // Solid Box 2x2x2 (halfExtents = 1,1,1), mass = 12 kg
    // I_xx = (1/12) * m * (w^2 + d^2) = (1/12) * 12 * (4 + 4) = 8
    Math::Vec3 boxI = InertiaCalculator::computeBoxInertia(Math::Vec3{1.0f, 1.0f, 1.0f}, 12.0f);
    EXPECT_FLOAT_EQ(boxI.x, 8.0f);
    EXPECT_FLOAT_EQ(boxI.y, 8.0f);
    EXPECT_FLOAT_EQ(boxI.z, 8.0f);

    // Solid Sphere radius = 2, mass = 10 kg
    // I = (2/5) * 10 * 4 = 16
    Math::Vec3 sphereI = InertiaCalculator::computeSphereInertia(2.0f, 10.0f);
    EXPECT_FLOAT_EQ(sphereI.x, 16.0f);
    EXPECT_FLOAT_EQ(sphereI.y, 16.0f);
    EXPECT_FLOAT_EQ(sphereI.z, 16.0f);
}

TEST(DynamicsTorqueTest, AngularAccelerationAndRotation) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3::zero();
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(desc);

    RigidBodyDesc bodyDesc;
    bodyDesc.motionType = MotionType::Dynamic;
    bodyDesc.mass = 3.0f;
    bodyDesc.transform.position = Math::Vec3::zero();
    bodyDesc.linearDamping = 0.0f;
    bodyDesc.angularDamping = 0.0f;

    BodyHandle handle = world.createBody(bodyDesc).value();
    ColliderDesc col;
    col.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    world.setBodyCollider(handle, col);

    // Apply constant torque around Y axis: tau = (0, 10, 0)
    const Math::Vec3 torque{0.0f, 10.0f, 0.0f};
    for (int i = 0; i < 60; ++i) {
        world.applyTorque(handle, torque);
        world.step(desc.fixedDeltaTime);
    }

    auto angVel = world.getBodyAngularVelocity(handle).value();
    EXPECT_GT(angVel.y, 0.0f);

    auto trans = world.getBodyTransform(handle).value();
    // Rotation should have changed from identity
    EXPECT_NE(trans.rotation.y, 0.0f);
    EXPECT_TRUE(trans.rotation.isFinite());
}

TEST(DynamicsStackingTest, StableTwoBoxStack) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;
    desc.velocityIterations = 12;

    PhysicsWorld world(desc);

    // 1. Static Floor Plane at y = 0
    RigidBodyDesc groundDesc;
    groundDesc.motionType = MotionType::Static;
    groundDesc.transform.position = Math::Vec3::zero();
    BodyHandle ground = world.createBody(groundDesc).value();

    ColliderDesc groundCol;
    groundCol.shape = PlaneShape{Math::Vec3::up(), 0.0f};
    world.setBodyCollider(ground, groundCol);

    // 2. Bottom Box: 1x1x1 (halfExtents = 0.5), initial center y = 0.5
    RigidBodyDesc b1Desc;
    b1Desc.motionType = MotionType::Dynamic;
    b1Desc.mass = 2.0f;
    b1Desc.transform.position = Math::Vec3{0.0f, 0.6f, 0.0f};
    BodyHandle b1 = world.createBody(b1Desc).value();

    ColliderDesc b1Col;
    b1Col.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    world.setBodyCollider(b1, b1Col);

    // 3. Top Box: 1x1x1, initial center y = 1.7
    RigidBodyDesc b2Desc;
    b2Desc.motionType = MotionType::Dynamic;
    b2Desc.mass = 2.0f;
    b2Desc.transform.position = Math::Vec3{0.0f, 1.7f, 0.0f};
    BodyHandle b2 = world.createBody(b2Desc).value();

    ColliderDesc b2Col;
    b2Col.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    world.setBodyCollider(b2, b2Col);

    // Step world for 120 steps (2 seconds)
    for (int i = 0; i < 120; ++i) {
        world.step(desc.fixedDeltaTime);
    }

    auto t1 = world.getBodyTransform(b1).value();
    auto t2 = world.getBodyTransform(b2).value();

    // Bottom box resting on ground at y ~ 0.5
    EXPECT_NEAR(t1.position.y, 0.5f, 0.08f);
    // Top box resting on bottom box at y ~ 1.5
    EXPECT_NEAR(t2.position.y, 1.5f, 0.12f);

    // Stack should not blow up or drift horizontally
    EXPECT_NEAR(t1.position.x, 0.0f, 0.05f);
    EXPECT_NEAR(t2.position.x, 0.0f, 0.05f);
}

TEST(DynamicsFrictionTest, SlidingDecelerationComparison) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;
    desc.velocityIterations = 10;

    PhysicsWorld world(desc);

    // Floor
    RigidBodyDesc groundDesc;
    groundDesc.motionType = MotionType::Static;
    BodyHandle ground = world.createBody(groundDesc).value();
    ColliderDesc groundCol;
    groundCol.shape = PlaneShape{Math::Vec3::up(), 0.0f};
    groundCol.friction = 1.0f;
    world.setBodyCollider(ground, groundCol);

    // Box 1: Low friction (slippery)
    RigidBodyDesc b1Desc;
    b1Desc.motionType = MotionType::Dynamic;
    b1Desc.mass = 1.0f;
    b1Desc.transform.position = Math::Vec3{0.0f, 0.5f, -2.0f};
    b1Desc.linearVelocity = Math::Vec3{10.0f, 0.0f, 0.0f};
    BodyHandle b1 = world.createBody(b1Desc).value();

    ColliderDesc c1;
    c1.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    c1.friction = 0.05f; // Ice
    world.setBodyCollider(b1, c1);

    // Box 2: High friction (rubber/rough)
    RigidBodyDesc b2Desc;
    b2Desc.motionType = MotionType::Dynamic;
    b2Desc.mass = 1.0f;
    b2Desc.transform.position = Math::Vec3{0.0f, 0.5f, 2.0f};
    b2Desc.linearVelocity = Math::Vec3{10.0f, 0.0f, 0.0f};
    BodyHandle b2 = world.createBody(b2Desc).value();

    ColliderDesc c2;
    c2.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    c2.friction = 0.8f; // Rubber
    world.setBodyCollider(b2, c2);

    for (int i = 0; i < 40; ++i) {
        world.step(desc.fixedDeltaTime);
    }

    auto v1 = world.getBodyLinearVelocity(b1).value();
    auto v2 = world.getBodyLinearVelocity(b2).value();

    // High friction body must have slowed down substantially more than low friction body
    EXPECT_LT(v2.x, v1.x);
    EXPECT_LT(v2.x, 5.0f);
}

TEST(DynamicsRestitutionTest, ElasticVsInelasticBounce) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(desc);

    // Floor
    RigidBodyDesc groundDesc;
    groundDesc.motionType = MotionType::Static;
    BodyHandle ground = world.createBody(groundDesc).value();
    ColliderDesc groundCol;
    groundCol.shape = PlaneShape{Math::Vec3::up(), 0.0f};
    groundCol.restitution = 1.0f;
    world.setBodyCollider(ground, groundCol);

    // Sphere 1: Bouncy (e = 0.8)
    RigidBodyDesc s1Desc;
    s1Desc.motionType = MotionType::Dynamic;
    s1Desc.mass = 1.0f;
    s1Desc.transform.position = Math::Vec3{-2.0f, 2.0f, 0.0f};
    BodyHandle s1 = world.createBody(s1Desc).value();

    ColliderDesc col1;
    col1.shape = SphereShape{0.5f};
    col1.restitution = 0.8f;
    world.setBodyCollider(s1, col1);

    // Sphere 2: Clay/Inelastic (e = 0.0)
    RigidBodyDesc s2Desc;
    s2Desc.motionType = MotionType::Dynamic;
    s2Desc.mass = 1.0f;
    s2Desc.transform.position = Math::Vec3{2.0f, 2.0f, 0.0f};
    BodyHandle s2 = world.createBody(s2Desc).value();

    ColliderDesc col2;
    col2.shape = SphereShape{0.5f};
    col2.restitution = 0.0f;
    world.setBodyCollider(s2, col2);

    // Step until impact and first rebound
    for (int i = 0; i < 45; ++i) {
        world.step(desc.fixedDeltaTime);
    }

    auto pos1 = world.getBodyTransform(s1).value().position;
    auto pos2 = world.getBodyTransform(s2).value().position;

    // The bouncy sphere rebounds higher than the clay sphere
    EXPECT_GT(pos1.y, pos2.y);
}

TEST(DynamicsJointTest, DistanceJointConservation) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;
    desc.velocityIterations = 15;

    PhysicsWorld world(desc);

    // Anchor body (fixed at origin)
    RigidBodyDesc anchorDesc;
    anchorDesc.motionType = MotionType::Static;
    anchorDesc.transform.position = Math::Vec3{0.0f, 5.0f, 0.0f};
    BodyHandle anchor = world.createBody(anchorDesc).value();

    // Bob body (swinging pendulum)
    RigidBodyDesc bobDesc;
    bobDesc.motionType = MotionType::Dynamic;
    bobDesc.mass = 1.0f;
    bobDesc.transform.position = Math::Vec3{2.0f, 5.0f, 0.0f}; // 2 meters to the right
    BodyHandle bob = world.createBody(bobDesc).value();

    DistanceJointDesc joint;
    joint.bodyA = anchor;
    joint.bodyB = bob;
    joint.localAnchorA = Math::Vec3::zero();
    joint.localAnchorB = Math::Vec3::zero();
    joint.targetDistance = 2.0f;
    joint.stiffness = 1.0f;

    world.createDistanceJoint(joint);

    // Simulate swinging pendulum for 60 steps
    for (int i = 0; i < 60; ++i) {
        world.step(desc.fixedDeltaTime);
    }

    auto posAnchor = world.getBodyTransform(anchor).value().position;
    auto posBob = world.getBodyTransform(bob).value().position;

    const Real distance = (posBob - posAnchor).length();
    // Target distance of 2.0m should be conserved within small tolerance
    EXPECT_NEAR(distance, 2.0f, 0.05f);
}

TEST(DynamicsSleepTest, InactiveBodySleepsAndWakesOnImpulse) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;
    desc.enableSleeping = true;

    PhysicsWorld world(desc);

    // Floor
    RigidBodyDesc groundDesc;
    groundDesc.motionType = MotionType::Static;
    BodyHandle ground = world.createBody(groundDesc).value();
    ColliderDesc groundCol;
    groundCol.shape = PlaneShape{Math::Vec3::up(), 0.0f};
    world.setBodyCollider(ground, groundCol);

    // Box placed gently on floor
    RigidBodyDesc boxDesc;
    boxDesc.motionType = MotionType::Dynamic;
    boxDesc.mass = 1.0f;
    boxDesc.transform.position = Math::Vec3{0.0f, 0.5f, 0.0f};
    BodyHandle box = world.createBody(boxDesc).value();

    ColliderDesc boxCol;
    boxCol.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    world.setBodyCollider(box, boxCol);

    // Let it rest for 60 steps (1.0s, exceeds sleep threshold)
    for (int i = 0; i < 60; ++i) {
        world.step(desc.fixedDeltaTime);
    }

    EXPECT_TRUE(world.isBodySleeping(box).value());

    // Applying an external impulse wakes the body
    world.applyCentralImpulse(box, Math::Vec3{0.0f, 5.0f, 0.0f});
    EXPECT_FALSE(world.isBodySleeping(box).value());
}

TEST(DynamicsCCDTest, FastMovingBodyDoesNotTunnel) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3::zero(); // Zero gravity to test pure velocity
    desc.fixedDeltaTime = 1.0f / 60.0f;
    desc.enableCCD = true;

    PhysicsWorld world(desc);

    // Thin Static Wall at z = 5.0
    RigidBodyDesc wallDesc;
    wallDesc.motionType = MotionType::Static;
    wallDesc.transform.position = Math::Vec3{0.0f, 0.0f, 5.0f};
    BodyHandle wall = world.createBody(wallDesc).value();

    ColliderDesc wallCol;
    wallCol.shape = BoxShape{Math::Vec3{5.0f, 5.0f, 0.2f}};
    world.setBodyCollider(wall, wallCol);

    // Bullet object at z = 0.0 moving towards wall at 300 m/s (moves 5 meters in 1 step!)
    RigidBodyDesc bulletDesc;
    bulletDesc.motionType = MotionType::Dynamic;
    bulletDesc.mass = 0.1f;
    bulletDesc.transform.position = Math::Vec3{0.0f, 0.0f, 0.0f};
    bulletDesc.linearVelocity = Math::Vec3{0.0f, 0.0f, 300.0f};
    BodyHandle bullet = world.createBody(bulletDesc).value();

    ColliderDesc bulletCol;
    bulletCol.shape = SphereShape{0.2f};
    world.setBodyCollider(bullet, bulletCol);

    world.step(desc.fixedDeltaTime);

    auto finalPos = world.getBodyTransform(bullet).value().position;
    // Without CCD, the bullet would have ended up at z = 5.0 + 300*(1/60) = 5.0+5.0 = 10.0 (tunneled through!)
    // With CCD, the bullet must be clamped before the wall (z <= 5.0)
    EXPECT_LE(finalPos.z, 5.0f);
}
