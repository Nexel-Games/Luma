#include <gtest/gtest.h>
#include <Luma/CRXSH/Water/WaterSurface.hpp>
#include <Luma/CRXSH/Water/GerstnerWaveField.hpp>
#include <Luma/CRXSH/Water/ShallowWaterSimulator.hpp>
#include <Luma/CRXSH/Water/BuoyancySolver.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Water;

TEST(WaterGerstnerTest, HeightAndNormalSanity) {
    auto ocean = GerstnerWaveField::createChoppyOcean(0.0f);

    Math::Vec3 pt{5.0f, 0.0f, -3.0f};
    Real h0 = ocean.sampleHeight(pt, 0.0f);
    Real h1 = ocean.sampleHeight(pt, 1.0f);

    EXPECT_TRUE(std::isfinite(h0));
    EXPECT_TRUE(std::isfinite(h1));
    EXPECT_NE(h0, h1); // Waves are moving over time

    Math::Vec3 normal = ocean.sampleNormal(pt, 0.5f);
    EXPECT_TRUE(normal.isFinite());
    EXPECT_NEAR(normal.length(), 1.0f, 1e-4f);
    EXPECT_GT(normal.y, 0.5f); // General upward tilt
}

TEST(WaterGerstnerTest, PresetAmplitudes) {
    auto lake = GerstnerWaveField::createCalmLake(0.0f);
    auto ocean = GerstnerWaveField::createChoppyOcean(0.0f);
    auto storm = GerstnerWaveField::createStorm(0.0f);

    Real lakePeak = 0.0f;
    Real oceanPeak = 0.0f;
    Real stormPeak = 0.0f;

    for (int i = 0; i < 20; ++i) {
        Math::Vec3 pos{static_cast<Real>(i) * 2.0f, 0.0f, 0.0f};
        lakePeak = std::max(lakePeak, std::abs(lake.sampleHeight(pos, 0.0f)));
        oceanPeak = std::max(oceanPeak, std::abs(ocean.sampleHeight(pos, 0.0f)));
        stormPeak = std::max(stormPeak, std::abs(storm.sampleHeight(pos, 0.0f)));
    }

    EXPECT_LT(lakePeak, oceanPeak);
    EXPECT_LT(oceanPeak, stormPeak);
}

TEST(WaterShallowTest, ImpulsePropagatesRadially) {
    ShallowWaterDesc desc;
    desc.resolutionX = 32;
    desc.resolutionZ = 32;
    desc.domainSizeX = 10.0f;
    desc.domainSizeZ = 10.0f;
    desc.waveSpeed = 4.0f;
    ShallowWaterSimulator water(desc);

    EXPECT_FLOAT_EQ(water.getAverageWaveEnergy(), 0.0f);

    // Drop impulse at center (0, 0, 0)
    water.injectImpulse(Math::Vec3{0.0f, 0.0f, 0.0f}, 1.0f, 5.0f);
    EXPECT_GT(water.getAverageWaveEnergy(), 0.0f);

    // Step 20 frames
    for (int step = 0; step < 20; ++step) {
        water.step(1.0f / 60.0f);
    }

    // Water height away from center should now be displaced by traveling ripple
    Math::Vec3 ripplePt{1.5f, 0.0f, 0.0f};
    Real hRipple = water.sampleHeight(ripplePt);
    EXPECT_NE(hRipple, 0.0f);
}

TEST(WaterBuoyancyTest, LightBoxFloatsInWater) {
    PhysicsWorldDesc wDesc;
    wDesc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    PhysicsWorld world(wDesc);

    // Create a light wooden cube: 1x1x1m, volume = 1 m^3
    // Half extents = 0.5
    // Density = 400 kg/m^3 -> mass = 400 kg
    RigidBodyDesc bodyDesc;
    bodyDesc.motionType = MotionType::Dynamic;
    bodyDesc.mass = 400.0f;
    bodyDesc.transform.position = Math::Vec3{0.0f, -0.5f, 0.0f}; // Submerged in water at y = 0
    BodyHandle box = world.createBody(bodyDesc).value();

    auto lake = GerstnerWaveField::createCalmLake(0.0f);
    BuoyancySolver buoyancy;
    buoyancy.registerBody(BuoyancySolver::createBoxBuoyancy(box, Math::Vec3{0.5f, 0.5f, 0.5f}, 1000.0f));

    // Simulate 120 steps
    for (int step = 0; step < 120; ++step) {
        buoyancy.step(world, lake, 1.0f / 60.0f, step * (1.0f / 60.0f));
        world.step(1.0f / 60.0f);
    }

    auto pos = world.getBodyTransform(box).value().position;
    // With density 400 kg/m^3, equilibrium submergence is 40% (y = -0.1)
    // Box should have floated up from -0.5 to near the water surface!
    EXPECT_GT(pos.y, -0.4f);
    EXPECT_LT(pos.y, 0.4f); // Stable near surface, not launched into space
}

TEST(WaterBuoyancyTest, DenseSphereSinks) {
    PhysicsWorldDesc wDesc;
    wDesc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    PhysicsWorld world(wDesc);

    // Create a dense iron sphere: radius 0.5m, volume = 0.523 m^3
    // Mass = 3000 kg (density ~5700 kg/m^3 >> water 1000)
    RigidBodyDesc bodyDesc;
    bodyDesc.motionType = MotionType::Dynamic;
    bodyDesc.mass = 3000.0f;
    bodyDesc.transform.position = Math::Vec3{0.0f, 0.0f, 0.0f};
    BodyHandle sphere = world.createBody(bodyDesc).value();

    auto lake = GerstnerWaveField::createCalmLake(0.0f);
    BuoyancySolver buoyancy;
    buoyancy.registerBody(BuoyancySolver::createSphereBuoyancy(sphere, 0.5f, 1000.0f));

    // Simulate 60 steps
    for (int step = 0; step < 60; ++step) {
        buoyancy.step(world, lake, 1.0f / 60.0f, step * (1.0f / 60.0f));
        world.step(1.0f / 60.0f);
    }

    auto pos = world.getBodyTransform(sphere).value().position;
    // Heavy sphere must sink downwards
    EXPECT_LT(pos.y, -1.0f);
}
