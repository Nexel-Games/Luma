#include <gtest/gtest.h>
#include <Luma/CRXSH/Gameplay/CharacterController.hpp>
#include <Luma/CRXSH/Vehicles/RaycastVehicle.hpp>
#include <Luma/CRXSH/Destruction/BreakableJoint.hpp>
#include <Luma/CRXSH/Destruction/DestructibleCompound.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <cmath>

using namespace Luma::CRXSH;

TEST(Phase8CharacterControllerTest, WalkJumpAndGroundDetection) {
    PhysicsWorld world;

    // Floor
    RigidBodyDesc floorDesc;
    floorDesc.motionType = MotionType::Static;
    floorDesc.transform.position = Math::Vec3{0.0f, 0.0f, 0.0f};
    auto floorHandle = world.createBody(floorDesc).value();

    Collision::ColliderDesc floorCol;
    floorCol.shape = Collision::PlaneShape{Math::Vec3::up(), 0.0f};
    world.setBodyCollider(floorHandle, floorCol);

    // Character Controller initialized at y = 1.0 (feet at 0.1)
    Gameplay::CharacterControllerDesc cDesc;
    cDesc.position = Math::Vec3{0.0f, 1.0f, 0.0f};
    cDesc.height = 1.8f;
    cDesc.walkSpeed = 5.0f;
    cDesc.jumpSpeed = 6.0f;

    Gameplay::KinematicCharacterController controller(cDesc);

    constexpr Real dt = 1.0f / 60.0f;

    // Step 1: Detect ground
    controller.update(dt, Math::Vec3::zero(), false, world);
    EXPECT_TRUE(controller.isGrounded());
    EXPECT_NEAR(controller.getPosition().y, 0.9f, 0.05f); // 1.8m height / 2 = 0.9m

    // Step 2: Walk forward along -Z (Math::Vec3::forward())
    for (int i = 0; i < 30; ++i) {
        controller.update(dt, Math::Vec3::forward(), false, world);
    }
    EXPECT_TRUE(controller.isGrounded());
    EXPECT_LT(controller.getPosition().z, -1.5f);

    // Step 3: Jump!
    controller.update(dt, Math::Vec3::forward(), true, world);
    EXPECT_FALSE(controller.isGrounded());
    EXPECT_GT(controller.getVelocity().y, 4.0f);

    // Step 4: Fall back down and land
    for (int i = 0; i < 90; ++i) {
        controller.update(dt, Math::Vec3::zero(), false, world);
    }
    EXPECT_TRUE(controller.isGrounded());
    EXPECT_NEAR(controller.getPosition().y, 0.9f, 0.05f);
}

TEST(Phase8CharacterControllerTest, StepClimbingObstacle) {
    PhysicsWorld world;

    // Floor
    RigidBodyDesc floorDesc;
    floorDesc.motionType = MotionType::Static;
    floorDesc.transform.position = Math::Vec3{0.0f, 0.0f, 0.0f};
    auto floorHandle = world.createBody(floorDesc).value();
    Collision::ColliderDesc floorCol;
    floorCol.shape = Collision::PlaneShape{Math::Vec3::up(), 0.0f};
    world.setBodyCollider(floorHandle, floorCol);

    // A low curb/step at z = -2.0 (height 0.25m, well within stepOffset 0.35m)
    RigidBodyDesc stepDesc;
    stepDesc.motionType = MotionType::Static;
    stepDesc.transform.position = Math::Vec3{0.0f, 0.125f, -2.0f};
    auto stepHandle = world.createBody(stepDesc).value();
    Collision::ColliderDesc stepCol;
    stepCol.shape = Collision::BoxShape{Math::Vec3{2.0f, 0.125f, 0.5f}};
    world.setBodyCollider(stepHandle, stepCol);

    Gameplay::CharacterControllerDesc cDesc;
    cDesc.position = Math::Vec3{0.0f, 1.0f, -0.5f};
    cDesc.stepOffset = 0.35f;
    Gameplay::KinematicCharacterController controller(cDesc);

    constexpr Real dt = 1.0f / 60.0f;
    for (int i = 0; i < 60; ++i) {
        controller.update(dt, Math::Vec3::forward(), false, world);
    }

    // Character successfully walked past the curb (z < -2.2) and stepped up
    EXPECT_LT(controller.getPosition().z, -2.2f);
}

TEST(Phase8RaycastVehicleTest, SuspensionCompressionAndDrive) {
    PhysicsWorld world;

    // Floor
    RigidBodyDesc floorDesc;
    floorDesc.motionType = MotionType::Static;
    auto floorHandle = world.createBody(floorDesc).value();
    Collision::ColliderDesc floorCol;
    floorCol.shape = Collision::PlaneShape{Math::Vec3::up(), 0.0f};
    world.setBodyCollider(floorHandle, floorCol);

    // Create default car at y = 1.2
    Vehicles::RaycastVehicle car = Vehicles::RaycastVehicle::createDefaultCar(world, Math::Vec3{0.0f, 1.2f, 0.0f});
    EXPECT_EQ(car.getWheelCount(), 4u);

    constexpr Real dt = 1.0f / 60.0f;

    // Simulate settling onto ground
    for (int i = 0; i < 60; ++i) {
        car.update(dt, world);
        world.step(dt);
    }

    // All 4 wheels should be in contact and compressed
    for (size_t w = 0; w < car.getWheelCount(); ++w) {
        EXPECT_TRUE(car.getWheelState(w).inContact);
        EXPECT_GT(car.getWheelState(w).compression, 0.0f);
        EXPECT_GT(car.getWheelState(w).suspensionForce, 0.0f);
    }

    // Apply forward throttle
    car.setThrottle(1.0f);
    for (int i = 0; i < 60; ++i) {
        car.update(dt, world);
        world.step(dt);
    }

    // Car must have accelerated forward (-Z)
    EXPECT_GT(car.getForwardSpeed(world), 1.0f);
    auto chassisTrans = world.getBodyTransform(car.getChassisBody()).value();
    EXPECT_LT(chassisTrans.position.z, -0.5f);
}

TEST(Phase8DestructionTest, BreakableJointSnapsUnderTension) {
    PhysicsWorld world;
    Destruction::BreakableJointManager breakManager(&world);

    // Static anchor at (0, 10, 0)
    RigidBodyDesc anchorDesc;
    anchorDesc.motionType = MotionType::Static;
    anchorDesc.transform.position = Math::Vec3{0.0f, 10.0f, 0.0f};
    auto anchorHandle = world.createBody(anchorDesc).value();

    // Heavy weight at (0, 7, 0)
    RigidBodyDesc weightDesc;
    weightDesc.motionType = MotionType::Dynamic;
    weightDesc.mass = 500.0f; // 500 kg
    weightDesc.transform.position = Math::Vec3{0.0f, 7.0f, 0.0f};
    auto weightHandle = world.createBody(weightDesc).value();

    // Distance joint with rest distance 1.0m (current distance is 3.0m -> huge tension!)
    Dynamics::DistanceJointDesc jDesc;
    jDesc.bodyA = anchorHandle;
    jDesc.bodyB = weightHandle;
    jDesc.targetDistance = 1.0f;
    auto jId = world.createDistanceJoint(jDesc).value();

    Destruction::BreakableJointDesc bDesc;
    bDesc.type = Dynamics::JointType::Distance;
    bDesc.jointId = jId;
    bDesc.bodyA = anchorHandle;
    bDesc.bodyB = weightHandle;
    bDesc.maxBreakForce = 2000.0f; // Low break force

    uint32_t bId = breakManager.registerBreakableJoint(bDesc);
    EXPECT_FALSE(breakManager.isBroken(bId));

    // Step break manager
    constexpr Real dt = 1.0f / 60.0f;
    breakManager.step(dt);

    // Joint must have broken due to exceeding maxBreakForce
    EXPECT_TRUE(breakManager.isBroken(bId));
    EXPECT_FALSE(world.isDistanceJointValid(jId));
}

TEST(Phase8DestructionTest, DestructibleCompoundFracturesOnImpact) {
    PhysicsWorld world;

    Destruction::DestructibleCompound pillar = Destruction::DestructibleCompound::createPillar(world, Math::Vec3{0.0f, 0.0f, 0.0f}, 3, 3);
    EXPECT_EQ(pillar.getShardCount(), 9u);
    EXPECT_FALSE(pillar.isFractured());

    // Small impulse below threshold should NOT fracture
    bool fracturedLow = pillar.applyDamage(Math::Vec3{0.0f, 1.0f, 0.0f}, 5.0f, world);
    EXPECT_FALSE(fracturedLow);
    EXPECT_FALSE(pillar.isFractured());

    // Heavy direct missile/cannon impact exceeding threshold (80 Ns)
    bool fracturedHigh = pillar.applyDamage(Math::Vec3{0.0f, 0.9f, 0.0f}, 80.0f, world);
    EXPECT_TRUE(fracturedHigh);
    EXPECT_TRUE(pillar.isFractured());
    EXPECT_GT(pillar.getFracturedCount(), 0u);
}
