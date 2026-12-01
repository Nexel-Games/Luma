#include <gtest/gtest.h>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <cmath>

using namespace Luma::CRXSH;

TEST(WorldHandleTest, HandleLifecycleAndStaleRejection) {
    PhysicsWorld world;

    RigidBodyDesc desc;
    desc.motionType = MotionType::Dynamic;
    desc.mass = 1.0f;

    auto result = world.createBody(desc);
    ASSERT_TRUE(result.isSuccess());
    BodyHandle handle = result.value();

    EXPECT_TRUE(world.isBodyValid(handle));
    EXPECT_EQ(world.getActiveBodyCount(), 1u);

    // Destroy body
    ResultStatus destroyStatus = world.destroyBody(handle);
    EXPECT_EQ(destroyStatus, ResultStatus::Success);
    EXPECT_FALSE(world.isBodyValid(handle));
    EXPECT_EQ(world.getActiveBodyCount(), 0u);

    // Stale handle should fail all queries
    auto transformResult = world.getBodyTransform(handle);
    EXPECT_EQ(transformResult.status(), ResultStatus::InvalidHandle);

    auto velResult = world.getBodyLinearVelocity(handle);
    EXPECT_EQ(velResult.status(), ResultStatus::InvalidHandle);

    // Create a new body reusing slot; old handle must remain invalid
    auto result2 = world.createBody(desc);
    ASSERT_TRUE(result2.isSuccess());
    BodyHandle handle2 = result2.value();

    EXPECT_TRUE(world.isBodyValid(handle2));
    EXPECT_FALSE(world.isBodyValid(handle)); // Stale handle still rejected!
}

TEST(WorldValidationTest, InvalidDescriptorRejection) {
    PhysicsWorld world;

    // Dynamic body with non-positive mass
    RigidBodyDesc invalidDesc1;
    invalidDesc1.motionType = MotionType::Dynamic;
    invalidDesc1.mass = 0.0f;
    EXPECT_EQ(world.createBody(invalidDesc1).status(), ResultStatus::InvalidArgument);

    invalidDesc1.mass = -5.0f;
    EXPECT_EQ(world.createBody(invalidDesc1).status(), ResultStatus::InvalidArgument);

    // Body with NaN position
    RigidBodyDesc invalidDesc2;
    invalidDesc2.transform.position.x = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(world.createBody(invalidDesc2).status(), ResultStatus::InvalidArgument);
}

TEST(WorldPhysicsTest, FreeFallAnalyticAccuracy) {
    PhysicsWorldDesc worldDesc;
    worldDesc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    worldDesc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(worldDesc);

    const Real y0 = 100.0f;
    RigidBodyDesc bodyDesc;
    bodyDesc.motionType = MotionType::Dynamic;
    bodyDesc.mass = 1.0f;
    bodyDesc.transform.position = Math::Vec3{0.0f, y0, 0.0f};
    bodyDesc.linearVelocity = Math::Vec3::zero();

    auto handleResult = world.createBody(bodyDesc);
    ASSERT_TRUE(handleResult.isSuccess());
    BodyHandle body = handleResult.value();

    const int steps = 60; // 1 second
    const Real dt = worldDesc.fixedDeltaTime;

    for (int i = 0; i < steps; ++i) {
        world.step(dt);
    }

    auto transform = world.getBodyTransform(body).value();
    auto velocity = world.getBodyLinearVelocity(body).value();

    const Real t = 1.0f;
    // Semi-implicit Euler for constant acceleration g:
    // v_n = v_0 + g * t = -9.81
    // y_n = y_0 + g * dt^2 * n*(n+1)/2 = y_0 + 0.5 * g * t^2 + 0.5 * g * dt * t
    const Real expectedV = worldDesc.gravity.y * t;
    EXPECT_NEAR(velocity.y, expectedV, 1e-4f);

    // Analytic continuous: 100 - 0.5 * 9.81 * 1.0 = 95.095
    // Discretization discrepancy for semi-implicit Euler is exactly 0.5 * g * dt
    const Real analyticContY = y0 + 0.5f * worldDesc.gravity.y * t * t;
    const Real eulerCorrection = 0.5f * worldDesc.gravity.y * dt * t;
    EXPECT_NEAR(transform.position.y, analyticContY + eulerCorrection, 1e-3f);
}

TEST(WorldPhysicsTest, ConstantVelocityKinematic) {
    PhysicsWorldDesc worldDesc;
    worldDesc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    worldDesc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(worldDesc);

    RigidBodyDesc kinematicDesc;
    kinematicDesc.motionType = MotionType::Kinematic;
    kinematicDesc.transform.position = Math::Vec3::zero();
    kinematicDesc.linearVelocity = Math::Vec3{5.0f, 0.0f, -2.0f};

    auto handleResult = world.createBody(kinematicDesc);
    ASSERT_TRUE(handleResult.isSuccess());
    BodyHandle body = handleResult.value();

    for (int i = 0; i < 60; ++i) {
        world.step(worldDesc.fixedDeltaTime);
    }

    auto transform = world.getBodyTransform(body).value();
    EXPECT_NEAR(transform.position.x, 5.0f, 1e-4f);
    EXPECT_NEAR(transform.position.y, 0.0f, 1e-4f); // Ignored gravity
    EXPECT_NEAR(transform.position.z, -2.0f, 1e-4f);
}

TEST(WorldPhysicsTest, RepeatabilityBitExactness) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld worldA(desc);
    PhysicsWorld worldB(desc);

    RigidBodyDesc bodyDesc;
    bodyDesc.motionType = MotionType::Dynamic;
    bodyDesc.mass = 3.75f;
    bodyDesc.transform.position = Math::Vec3{1.0f, 50.0f, -3.0f};
    bodyDesc.linearVelocity = Math::Vec3{0.5f, 2.0f, -1.0f};

    auto handleA = worldA.createBody(bodyDesc).value();
    auto handleB = worldB.createBody(bodyDesc).value();

    for (int i = 0; i < 120; ++i) {
        worldA.step(desc.fixedDeltaTime);
        worldB.step(desc.fixedDeltaTime);
    }

    auto transA = worldA.getBodyTransform(handleA).value();
    auto transB = worldB.getBodyTransform(handleB).value();

    EXPECT_EQ(transA.position.x, transB.position.x);
    EXPECT_EQ(transA.position.y, transB.position.y);
    EXPECT_EQ(transA.position.z, transB.position.z);
}
