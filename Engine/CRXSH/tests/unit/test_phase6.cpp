#include <gtest/gtest.h>
#include <Luma/CRXSH/Fluid/SpatialHashGrid.hpp>
#include <Luma/CRXSH/Fluid/FluidKernels.hpp>
#include <Luma/CRXSH/Fluid/FluidSimulator.hpp>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Fluid;

TEST(Phase6FluidTest, SpatialHashGridNeighborQuery) {
    SpatialHashGrid grid(0.5f);
    std::vector<Math::Vec3> positions = {
        Math::Vec3{0.0f, 0.0f, 0.0f},
        Math::Vec3{0.2f, 0.1f, 0.0f}, // Close neighbor (< 0.5)
        Math::Vec3{5.0f, 5.0f, 5.0f}  // Far away
    };

    grid.clear(static_cast<uint32_t>(positions.size()));
    for (uint32_t i = 0; i < positions.size(); ++i) {
        grid.insert(i, positions[i]);
    }

    std::vector<uint32_t> neighbors;
    grid.forEachNeighbor(positions[0], 0.5f, positions, [&](uint32_t idx, Real distSq) {
        (void)distSq;
        neighbors.push_back(idx);
    });

    // Neighbors of (0,0,0) should include particle 0 and particle 1, but NOT particle 2
    EXPECT_GE(neighbors.size(), 2u);
    EXPECT_TRUE(std::find(neighbors.begin(), neighbors.end(), 0u) != neighbors.end());
    EXPECT_TRUE(std::find(neighbors.begin(), neighbors.end(), 1u) != neighbors.end());
    EXPECT_TRUE(std::find(neighbors.begin(), neighbors.end(), 2u) == neighbors.end());
}

TEST(Phase6FluidTest, SPHKernelsPoly6AndSpikyProperties) {
    constexpr Real h = 0.3f;
    SPHKernels kernels(h);

    // At r = 0, Poly6 is positive maximum
    Real w0 = kernels.poly6(0.0f);
    EXPECT_GT(w0, 0.0f);

    // At r = h/2, Poly6 is positive and less than w0
    Real wMid = kernels.poly6((h * 0.5f) * (h * 0.5f));
    EXPECT_GT(wMid, 0.0f);
    EXPECT_LT(wMid, w0);

    // At r >= h, Poly6 is exactly 0
    Real wEdge = kernels.poly6(h * h);
    Real wOutside = kernels.poly6((h * 1.2f) * (h * 1.2f));
    EXPECT_FLOAT_EQ(wEdge, 0.0f);
    EXPECT_FLOAT_EQ(wOutside, 0.0f);

    // Spiky gradient points in direction of -rVec
    Math::Vec3 rVec{0.1f, 0.0f, 0.0f};
    Math::Vec3 grad = kernels.spikyGradient(rVec, rVec.lengthSquared());
    EXPECT_TRUE(grad.isFinite());
    EXPECT_LT(grad.x, 0.0f);
}

TEST(Phase6FluidTest, FluidConservesParticleCount) {
    FluidDesc desc;
    FluidSimulator fluid(desc);

    // Spawn 4x4x4 block = 64 particles
    fluid.spawnBlock(Math::Vec3{-0.3f, 1.0f, -0.3f}, Math::Vec3{0.3f, 1.6f, 0.3f}, 0.2f);
    uint32_t initialCount = fluid.getParticleCount();
    EXPECT_GT(initialCount, 10u);

    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 60; ++step) {
        fluid.step(1.0f / 60.0f, gravity);
    }

    EXPECT_EQ(fluid.getParticleCount(), initialCount);
    EXPECT_EQ(fluid.getStats().particleCount, initialCount);
}

TEST(Phase6FluidTest, FluidRemainsWithinClosedContainer) {
    FluidDesc desc;
    desc.containerBounds = Math::AABB{
        Math::Vec3{-1.0f, 0.0f, -1.0f},
        Math::Vec3{1.0f, 3.0f, 1.0f}
    };
    desc.enableContainerBounds = true;

    FluidSimulator fluid(desc);
    fluid.spawnBlock(Math::Vec3{-0.4f, 1.0f, -0.4f}, Math::Vec3{0.4f, 1.8f, 0.4f}, 0.2f);

    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 120; ++step) {
        fluid.step(1.0f / 60.0f, gravity);
    }

    // Every particle must remain strictly within the container bounds
    for (const auto& p : fluid.getParticles()) {
        EXPECT_GE(p.position.x, desc.containerBounds.min.x - 0.01f);
        EXPECT_LE(p.position.x, desc.containerBounds.max.x + 0.01f);
        EXPECT_GE(p.position.y, desc.containerBounds.min.y - 0.01f);
        EXPECT_LE(p.position.y, desc.containerBounds.max.y + 0.01f);
        EXPECT_GE(p.position.z, desc.containerBounds.min.z - 0.01f);
        EXPECT_LE(p.position.z, desc.containerBounds.max.z + 0.01f);
    }
}

TEST(Phase6FluidTest, FluidNoRunawayVelocityOrNaNs) {
    FluidDesc desc;
    FluidSimulator fluid(desc);
    fluid.spawnBlock(Math::Vec3{-0.3f, 2.0f, -0.3f}, Math::Vec3{0.3f, 2.6f, 0.3f}, 0.2f);

    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 100; ++step) {
        fluid.step(1.0f / 60.0f, gravity);
        const auto& stats = fluid.getStats();

        EXPECT_FALSE(std::isnan(stats.maxVelocity));
        EXPECT_FALSE(std::isnan(stats.avgDensityError));
        // Max velocity should remain physically reasonable (no explosions)
        EXPECT_LT(stats.maxVelocity, 50.0f);
    }
}

TEST(Phase6FluidTest, FluidDeflectsAroundObstacleSphere) {
    FluidDesc desc;
    FluidSimulator fluid(desc);

    Particles::SphereCollider sphere;
    sphere.center = Math::Vec3{0.0f, 1.0f, 0.0f};
    sphere.radius = 0.6f;
    fluid.addSphereCollider(sphere);

    // Spawn fluid block directly above the sphere
    fluid.spawnBlock(Math::Vec3{-0.2f, 2.0f, -0.2f}, Math::Vec3{0.2f, 2.5f, 0.2f}, 0.15f);

    const Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    for (int step = 0; step < 80; ++step) {
        fluid.step(1.0f / 60.0f, gravity);
    }

    // Verify no fluid particle penetrated inside the obstacle sphere
    for (const auto& p : fluid.getParticles()) {
        Real dist = (p.position - sphere.center).length();
        EXPECT_GE(dist, sphere.radius - 0.05f);
    }
}
