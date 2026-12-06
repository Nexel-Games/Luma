#include <gtest/gtest.h>
#include <Luma/CRXSH/SoftBody/SoftBodySimulator.hpp>
#include <Luma/CRXSH/Coupling/MultiphysicsCoupler.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <cmath>

using namespace Luma::CRXSH;

TEST(Phase7SoftBodyTest, SoftBodyLatticeGeneration) {
    SoftBody::SoftBodyDesc desc;
    desc.resolutionX = 3;
    desc.resolutionY = 3;
    desc.resolutionZ = 3;
    desc.halfExtents = Math::Vec3{1.0f, 1.0f, 1.0f};

    SoftBody::SoftBodySimulator sim(desc);

    EXPECT_EQ(sim.getParticles().size(), 27u); // 3 * 3 * 3
    EXPECT_GT(sim.computeInitialVolume(), 0.0f);
    EXPECT_NEAR(sim.computeVolumeErrorFraction(), 0.0f, 1e-4f);
}

TEST(Phase7SoftBodyTest, VolumeConservationOnImpact) {
    SoftBody::SoftBodyDesc desc;
    desc.center = Math::Vec3{0.0f, 3.0f, 0.0f};
    desc.halfExtents = Math::Vec3{0.6f, 0.6f, 0.6f};
    desc.resolutionX = 3;
    desc.resolutionY = 3;
    desc.resolutionZ = 3;
    desc.edgeCompliance = 0.0001f;
    desc.volumeCompliance = 0.00002f; // Stiff volume conservation
    desc.damping = 0.01f;

    SoftBody::SoftBodySimulator sim(desc);
    sim.setGroundCollision(true, 0.0f);

    const Real initialVol = sim.computeInitialVolume();
    EXPECT_GT(initialVol, 0.0f);

    Real maxVolError = 0.0f;
    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    constexpr Real dt = 1.0f / 120.0f;

    // Simulate 2 seconds of drop, impact, squash and bounce
    for (int step = 0; step < 240; ++step) {
        sim.step(dt, gravity);
        Real err = sim.computeVolumeErrorFraction();
        if (err > maxVolError) {
            maxVolError = err;
        }
    }

    // Com must have landed near ground
    Math::Vec3 com = sim.computeCenterOfMass();
    EXPECT_GT(com.y, 0.0f);
    EXPECT_LT(com.y, 2.0f);

    // Volume must be conserved within 3.5% even during violent ground impact
    EXPECT_LT(maxVolError, 0.035f);
}

TEST(Phase7CouplingTest, CoupledRopeWreckingBall) {
    PhysicsWorld world;
    Coupling::MultiphysicsCoupler coupler(&world);

    // 1. Create a rope hanging from (0, 10, 0) down to (0, 6, 0)
    Particles::RopeDesc ropeDesc;
    ropeDesc.startPoint = Math::Vec3{0.0f, 10.0f, 0.0f};
    ropeDesc.endPoint = Math::Vec3{0.0f, 6.0f, 0.0f};
    ropeDesc.segmentCount = 10;
    ropeDesc.totalLength = 4.0f;
    ropeDesc.pinStart = true;
    ropeDesc.pinEnd = false;

    Particles::RopeSimulator rope(ropeDesc);

    // 2. Create a heavy steel sphere at (0, 6, 0)
    RigidBodyDesc ballDesc;
    ballDesc.motionType = MotionType::Dynamic;
    ballDesc.transform.position = Math::Vec3{0.0f, 6.0f, 0.0f};
    ballDesc.mass = 50.0f;
    auto ballHandleRes = world.createBody(ballDesc);
    ASSERT_TRUE(ballHandleRes.isSuccess());
    BodyHandle ballHandle = ballHandleRes.value();

    Collision::ColliderDesc sphereCol;
    sphereCol.shape = Collision::SphereShape{0.5f};
    world.setBodyCollider(ballHandle, sphereCol);

    // 3. Attach rope bottom (last particle) to the ball
    uint32_t lastParticleIdx = rope.getParticleCount() - 1;
    coupler.attachRopeToBody(&rope, lastParticleIdx, ballHandle, Math::Vec3::zero(), Coupling::AttachmentType::TwoWay, 80000.0f);

    // Give ball an initial lateral impulse to start swinging
    world.applyCentralImpulse(ballHandle, Math::Vec3{150.0f, 0.0f, 0.0f});

    constexpr Real dt = 1.0f / 120.0f;
    for (int step = 0; step < 120; ++step) {
        coupler.preStep(dt);
        rope.step(dt, Math::Vec3{0.0f, -9.81f, 0.0f});
        coupler.postStep(dt);
        world.step(dt);
    }

    // Ball should be swinging, suspended near y = 6.0
    auto ballTrans = world.getBodyTransform(ballHandle).value();
    EXPECT_GT(ballTrans.position.y, 4.0f);
    EXPECT_LT(ballTrans.position.y, 8.0f);
    // Ball position and rope end particle position should be tightly coupled (< 0.15m)
    const auto& lastParticle = rope.getParticles()[lastParticleIdx];
    Real dist = (ballTrans.position - lastParticle.position).length();
    EXPECT_LT(dist, 0.15f);
}

TEST(Phase7CouplingTest, CoupledClothFlagPole) {
    PhysicsWorld world;
    Coupling::MultiphysicsCoupler coupler(&world);

    // Create moving flagpole kinematic body
    RigidBodyDesc poleDesc;
    poleDesc.motionType = MotionType::Kinematic;
    poleDesc.transform.position = Math::Vec3{0.0f, 5.0f, 0.0f};
    poleDesc.linearVelocity = Math::Vec3{2.0f, 0.0f, 0.0f}; // Moving in +X
    auto poleHandleRes = world.createBody(poleDesc);
    ASSERT_TRUE(poleHandleRes.isSuccess());
    BodyHandle poleHandle = poleHandleRes.value();

    // Create cloth with corner at (0, 5, 0)
    Particles::ClothDesc clothDesc;
    clothDesc.origin = Math::Vec3{0.0f, 5.0f, 0.0f};
    clothDesc.width = 2.0f;
    clothDesc.height = 2.0f;
    clothDesc.resolutionX = 4;
    clothDesc.resolutionZ = 4;
    clothDesc.pinTopEdge = false;
    clothDesc.pinCornersOnly = false;

    Particles::ClothSimulator cloth(clothDesc);

    // Attach particle 0 to the moving pole
    coupler.attachClothToBody(&cloth, 0, poleHandle, Math::Vec3::zero(), Coupling::AttachmentType::Kinematic);

    constexpr Real dt = 1.0f / 60.0f;
    for (int step = 0; step < 60; ++step) {
        coupler.preStep(dt);
        cloth.step(dt, Math::Vec3{0.0f, -9.81f, 0.0f});
        coupler.postStep(dt);
        world.step(dt);
    }

    auto poleTrans = world.getBodyTransform(poleHandle).value();
    const auto& p0 = cloth.getParticles()[0];

    // Particle 0 must have faithfully tracked the pole's motion
    EXPECT_NEAR(p0.position.x, poleTrans.position.x, 0.05f);
    EXPECT_NEAR(p0.position.y, poleTrans.position.y, 0.05f);
    EXPECT_NEAR(p0.position.z, poleTrans.position.z, 0.05f);
}
