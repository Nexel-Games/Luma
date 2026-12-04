#include <gtest/gtest.h>
#include <Luma/CRXSH/Particles/WindField.hpp>
#include <Luma/CRXSH/Particles/XPBDConstraints.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp>
#include <Luma/CRXSH/Particles/RopeSimulator.hpp>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Particles;

TEST(Phase5WindTest, UniformAndRadialSampling) {
    WindFieldDesc desc;
    desc.mode = WindMode::Uniform;
    desc.baseVelocity = Math::Vec3{15.0f, 0.0f, 0.0f};

    WindField wind(desc);
    Math::Vec3 sample1 = wind.sample(Math::Vec3{0.0f, 5.0f, 0.0f}, 0.0f);
    EXPECT_FLOAT_EQ(sample1.x, 15.0f);
    EXPECT_FLOAT_EQ(sample1.y, 0.0f);
    EXPECT_FLOAT_EQ(sample1.z, 0.0f);

    desc.mode = WindMode::Vortex;
    desc.origin = Math::Vec3{0.0f, 0.0f, 0.0f};
    desc.radius = 10.0f;
    desc.vortexSpeed = 10.0f;
    wind.setDesc(desc);

    Math::Vec3 sampleVortex = wind.sample(Math::Vec3{5.0f, 0.0f, 0.0f}, 0.0f);
    EXPECT_TRUE(sampleVortex.isFinite());
    // Tangent at (5, 0, 0) should point in +Z direction
    EXPECT_GT(sampleVortex.z, 0.0f);
}

TEST(Phase5WindTest, SeededGustDeterministic) {
    WindFieldDesc desc;
    desc.mode = WindMode::SeededGust;
    desc.baseVelocity = Math::Vec3{5.0f, 0.0f, 0.0f};
    desc.gustMagnitude = 10.0f;
    desc.seed = 42;

    WindField wind(desc);
    Math::Vec3 sA = wind.sample(Math::Vec3{2.0f, 1.0f, 3.0f}, 1.5f);
    Math::Vec3 sB = wind.sample(Math::Vec3{2.0f, 1.0f, 3.0f}, 1.5f);

    EXPECT_FLOAT_EQ(sA.x, sB.x);
    EXPECT_FLOAT_EQ(sA.y, sB.y);
    EXPECT_FLOAT_EQ(sA.z, sB.z);
    EXPECT_GE(sA.x, 5.0f);
}

TEST(Phase5ClothTest, PinnedClothRemainsPinned) {
    ClothDesc desc;
    desc.resolutionX = 8;
    desc.resolutionZ = 8;
    desc.width = 2.0f;
    desc.height = 2.0f;
    desc.origin = Math::Vec3{0.0f, 5.0f, 0.0f};
    desc.pinTopEdge = true;

    ClothSimulator cloth(desc);
    const auto& initialParticles = cloth.getParticles();
    std::vector<Math::Vec3> initialPinnedPositions;
    for (uint32_t i = 0; i < desc.resolutionX; ++i) {
        initialPinnedPositions.push_back(initialParticles[i].position);
    }
    const uint32_t bottomIdx = (desc.resolutionZ - 1) * desc.resolutionX;
    const Real initialBottomY = initialParticles[bottomIdx].position.y;

    // Step 120 frames with gravity
    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 120; ++step) {
        cloth.step(1.0f / 60.0f, gravity);
    }

    const auto& simulatedParticles = cloth.getParticles();
    for (uint32_t i = 0; i < desc.resolutionX; ++i) {
        EXPECT_NEAR(simulatedParticles[i].position.x, initialPinnedPositions[i].x, 1e-4f);
        EXPECT_NEAR(simulatedParticles[i].position.y, initialPinnedPositions[i].y, 1e-4f);
        EXPECT_NEAR(simulatedParticles[i].position.z, initialPinnedPositions[i].z, 1e-4f);
    }

    // Bottom particles must have dropped under gravity
    EXPECT_LT(simulatedParticles[bottomIdx].position.y, initialBottomY);
}

TEST(Phase5ClothTest, ClothDrapesOverSphereCollider) {
    ClothDesc desc;
    desc.resolutionX = 10;
    desc.resolutionZ = 10;
    desc.width = 2.5f;
    desc.height = 2.5f;
    desc.origin = Math::Vec3{0.0f, 4.0f, 0.0f};
    desc.pinTopEdge = false; // Free falling cloth

    ClothSimulator cloth(desc);

    // Place a sphere directly below cloth center
    SphereCollider sphere;
    sphere.center = Math::Vec3{0.0f, 2.0f, 0.0f};
    sphere.radius = 1.0f;
    cloth.addSphereCollider(sphere);

    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 100; ++step) {
        cloth.step(1.0f / 60.0f, gravity);
    }

    // Verify no particle penetrated inside the sphere
    const auto& particles = cloth.getParticles();
    for (const auto& p : particles) {
        Real dist = (p.position - sphere.center).length();
        EXPECT_GE(dist, sphere.radius - 0.05f);
    }
}

TEST(Phase5ClothTest, WindDeflectsCloth) {
    ClothDesc desc;
    desc.resolutionX = 8;
    desc.resolutionZ = 8;
    desc.origin = Math::Vec3{0.0f, 5.0f, 0.0f};
    desc.pinTopEdge = true;

    // Simulate without wind
    ClothSimulator clothNoWind(desc);
    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 60; ++step) {
        clothNoWind.step(1.0f / 60.0f, gravity, nullptr);
    }

    // Simulate with strong horizontal wind along +Z
    ClothSimulator clothWithWind(desc);
    WindFieldDesc windDesc;
    windDesc.mode = WindMode::Uniform;
    windDesc.baseVelocity = Math::Vec3{0.0f, 0.0f, 20.0f};
    WindField wind(windDesc);

    for (int step = 0; step < 60; ++step) {
        clothWithWind.step(1.0f / 60.0f, gravity, &wind);
    }

    uint32_t bottomIdx = (desc.resolutionZ - 1) * desc.resolutionX + (desc.resolutionX / 2);
    Real zNoWind = clothNoWind.getParticles()[bottomIdx].position.z;
    Real zWithWind = clothWithWind.getParticles()[bottomIdx].position.z;

    // Wind along +Z should blow bottom of cloth in +Z
    EXPECT_GT(zWithWind, zNoWind + 0.3f);
}

TEST(Phase5ClothTest, FallingVerticalClothFoldsInsteadOfFlattening) {
    ClothDesc desc;
    desc.resolutionX = 12;
    desc.resolutionZ = 12;
    desc.width = 2.0f;
    desc.height = 2.0f;
    desc.origin = Math::Vec3{0.0f, 2.5f, 0.0f};
    desc.orientation = ClothOrientation::VerticalXY;
    desc.pinTopEdge = false;
    desc.applyPreset(ClothMaterialPreset::Cotton);
    desc.selfCollision = true;

    ClothSimulator cloth(desc);
    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 120; ++step) {
        cloth.step(1.0f / 60.0f, gravity, nullptr);
    }

    const Math::AABB aabb = cloth.computeAABB();
    const Real zSpread = aabb.max.z - aabb.min.z;
    const Real yHeight = aabb.max.y - aabb.min.y;
    // With friction + self-collision + soft bending + symmetry break, a vertical cloth
    // buckles and folds into a pile on the ground rather than standing upright or flattening.
    EXPECT_GT(zSpread, 0.15f);
    EXPECT_LT(zSpread, 1.5f);
    EXPECT_LT(yHeight, 1.0f);
    EXPECT_GT(yHeight, 0.05f);
}

TEST(Phase5ClothTest, ClothSelfCollisionPreventsClipping) {
    ClothDesc desc;
    desc.resolutionX = 10;
    desc.resolutionZ = 10;
    desc.width = 2.0f;
    desc.height = 2.0f;
    desc.origin = Math::Vec3{0.0f, 3.0f, 0.0f};
    desc.orientation = ClothOrientation::VerticalXY;
    desc.pinTopEdge = false;
    desc.applyPreset(ClothMaterialPreset::Cotton);
    desc.selfCollision = true;
    desc.selfCollisionThickness = 0.04f;

    ClothSimulator cloth(desc);
    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 150; ++step) {
        cloth.step(1.0f / 60.0f, gravity, nullptr);
    }

    // Verify no non-adjacent particles are closer than 50% of selfCollisionThickness
    const auto& particles = cloth.getParticles();
    const uint32_t nx = desc.resolutionX;
    for (uint32_t a = 0; a < particles.size(); ++a) {
        const int32_t ax = static_cast<int32_t>(a % nx);
        const int32_t az = static_cast<int32_t>(a / nx);
        for (uint32_t b = a + 1; b < particles.size(); ++b) {
            const int32_t bx = static_cast<int32_t>(b % nx);
            const int32_t bz = static_cast<int32_t>(b / nx);
            if (std::abs(ax - bx) <= 1 && std::abs(az - bz) <= 1) continue;
            const Real dist = (particles[a].position - particles[b].position).length();
            EXPECT_GT(dist, desc.selfCollisionThickness * 0.5f);
        }
    }
}

TEST(Phase5RopeTest, RopeConservesTargetLengthUnderGravity) {
    RopeDesc desc;
    desc.segmentCount = 15;
    desc.totalLength = 3.0f;
    desc.startPoint = Math::Vec3{0.0f, 5.0f, 0.0f};
    desc.endPoint = Math::Vec3{2.0f, 5.0f, 0.0f};
    desc.pinStart = true;
    desc.pinEnd = false; // Swinging pendulum rope

    RopeSimulator rope(desc);
    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};

    for (int step = 0; step < 120; ++step) {
        rope.step(1.0f / 60.0f, gravity);
    }

    Real lengthError = rope.computeLengthErrorFraction();
    // Length error should stay well under 2%
    EXPECT_LT(lengthError, 0.02f);
}

TEST(Phase5RopeTest, FreeFallingRopeRestsOnGround) {
    RopeDesc desc;
    desc.segmentCount = 10;
    desc.totalLength = 2.0f;
    desc.startPoint = Math::Vec3{0.0f, 2.0f, 0.0f};
    desc.endPoint = Math::Vec3{1.5f, 2.0f, 0.0f};
    desc.pinStart = false; // Free fall
    desc.pinEnd = false;

    RopeSimulator rope(desc);
    rope.setGroundCollision(true, 0.0f);

    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 100; ++step) {
        rope.step(1.0f / 60.0f, gravity);
    }

    // Every particle should be on or above the ground plane
    for (const auto& p : rope.getParticles()) {
        EXPECT_GE(p.position.y, -1e-4f);
    }
}
