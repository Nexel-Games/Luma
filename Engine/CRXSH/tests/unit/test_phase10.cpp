#include <gtest/gtest.h>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>
#include <Luma/CRXSH/Gameplay/Ragdoll.hpp>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Math;
using namespace Luma::CRXSH::Gameplay;

TEST(Phase10_Ragdoll, SkeletonHierarchyAndBoneCount) {
    PhysicsWorldDesc wDesc;
    PhysicsWorld world(wDesc);

    RagdollDesc rDesc;
    rDesc.rootPosition = Vec3(0.0f, 5.0f, 0.0f);
    Ragdoll ragdoll(world, rDesc);

    EXPECT_TRUE(ragdoll.isValid());
    EXPECT_EQ(ragdoll.getBoneCount(), static_cast<size_t>(BoneId::Count));
    EXPECT_EQ(ragdoll.getBoneCount(), 11u);

    // Verify all bones exist in the world
    for (size_t b = 0; b < ragdoll.getBoneCount(); ++b) {
        BodyHandle handle = ragdoll.getBoneBody(static_cast<BoneId>(b));
        EXPECT_TRUE(world.isBodyValid(handle));
    }

    // Verify initial Center of Mass is near root position
    Vec3 com = ragdoll.computeCenterOfMass(world);
    EXPECT_NEAR(com.x, 0.0f, 0.1f);
    EXPECT_NEAR(com.y, 4.8f, 0.6f);
    EXPECT_NEAR(com.z, 0.0f, 0.1f);
}

TEST(Phase10_Ragdoll, FreeFallAndGroundSettling) {
    PhysicsWorldDesc wDesc;
    wDesc.gravity = Vec3(0.0f, -9.81f, 0.0f);
    wDesc.fixedDeltaTime = 1.0f / 60.0f;
    PhysicsWorld world(wDesc);

    // Static ground plane at y = 0
    RigidBodyDesc groundDesc;
    groundDesc.motionType = MotionType::Static;
    groundDesc.transform.position = Vec3(0.0f, 0.0f, 0.0f);
    auto gRes = world.createBody(groundDesc);
    ASSERT_TRUE(gRes.isSuccess());

    Collision::ColliderDesc gCol;
    gCol.shape = Collision::PlaneShape{Vec3::up(), 0.0f};
    gCol.friction = 0.6f;
    world.setBodyCollider(gRes.value(), gCol);

    // Ragdoll dropped from 2.5m
    RagdollDesc rDesc;
    rDesc.rootPosition = Vec3(0.0f, 2.5f, 0.0f);
    Ragdoll ragdoll(world, rDesc);

    // Simulate 90 frames (~1.5s)
    for (int step = 0; step < 90; ++step) {
        world.step(1.0f / 60.0f);
    }

    // Center of mass must have fallen towards ground and stabilized above y = 0
    Vec3 com = ragdoll.computeCenterOfMass(world);
    EXPECT_LT(com.y, 2.5f);
    EXPECT_GE(com.y, 0.0f);

    // Every bone must be above the floor (taking half-extents into account)
    for (size_t b = 0; b < ragdoll.getBoneCount(); ++b) {
        BodyHandle h = ragdoll.getBoneBody(static_cast<BoneId>(b));
        auto tf = world.getBodyTransform(h).value();
        EXPECT_GE(tf.position.y, -0.1f);
    }

    // Joint constraint check: Distance between Pelvis and Spine remains bounded
    BodyHandle pelvis = ragdoll.getBoneBody(BoneId::Pelvis);
    BodyHandle spine = ragdoll.getBoneBody(BoneId::Spine);
    Vec3 posPelvis = world.getBodyTransform(pelvis).value().position;
    Vec3 posSpine = world.getBodyTransform(spine).value().position;
    Real distPelvisSpine = (posSpine - posPelvis).length();

    // Rest length is ~0.30m; under impact should stay within [0.10m, 0.60m]
    EXPECT_GT(distPelvisSpine, 0.10f);
    EXPECT_LT(distPelvisSpine, 0.60f);
}

TEST(Phase10_Ragdoll, ImpulseResponse) {
    PhysicsWorldDesc wDesc;
    PhysicsWorld world(wDesc);

    RagdollDesc rDesc;
    rDesc.rootPosition = Vec3(0.0f, 5.0f, 0.0f);
    Ragdoll ragdoll(world, rDesc);

    // Apply forward and upward impulse blast
    Vec3 blastImpulse(0.0f, 200.0f, -300.0f);
    ragdoll.applyImpulse(world, blastImpulse);

    world.step(1.0f / 60.0f);

    // Pelvis velocity should have gained upward and forward momentum
    BodyHandle pelvis = ragdoll.getBoneBody(BoneId::Pelvis);
    Vec3 vel = world.getBodyLinearVelocity(pelvis).value();
    EXPECT_GT(vel.y, 0.0f);
    EXPECT_LT(vel.z, 0.0f);
}

TEST(Phase10_Ragdoll, CleanDestruction) {
    PhysicsWorldDesc wDesc;
    PhysicsWorld world(wDesc);

    RagdollDesc rDesc;
    rDesc.rootPosition = Vec3(0.0f, 5.0f, 0.0f);
    Ragdoll ragdoll(world, rDesc);

    EXPECT_TRUE(ragdoll.isValid());
    auto bones = ragdoll.getAllBones();

    // Destroy ragdoll
    ragdoll.destroy(world);

    EXPECT_FALSE(ragdoll.isValid());
    for (BodyHandle h : bones) {
        EXPECT_FALSE(world.isBodyValid(h));
    }
}
