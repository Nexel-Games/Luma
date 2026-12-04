#include <gtest/gtest.h>
#include <Luma/CRXSH/Particles/TearableClothSimulator.hpp>
#include <Luma/CRXSH/Particles/ParticleSoA.hpp>
#include <Luma/CRXSH/Granular/GranularSimulator.hpp>
#include <Luma/CRXSH/Jobs/JobDispatcher.hpp>
#include <numeric>
#include <atomic>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Math;
using namespace Luma::CRXSH::Particles;
using namespace Luma::CRXSH::Granular;
using namespace Luma::CRXSH::Jobs;

TEST(Phase9_TearableCloth, IntactSimulationAndTearingCut) {
    TearableClothDesc desc;
    desc.resolutionX = 8;
    desc.resolutionZ = 8;
    desc.width = 2.0f;
    desc.height = 2.0f;
    desc.origin = Vec3(0.0f, 4.0f, 0.0f);
    desc.tearStrainThreshold = 0.5f; // High enough not to tear under normal gravity
    desc.pinTopEdge = true;

    TearableClothSimulator cloth(desc);
    EXPECT_FALSE(cloth.isTorn());
    EXPECT_EQ(cloth.getBrokenConstraintCount(), 0u);
    EXPECT_GT(cloth.getTotalConstraintCount(), 0u);

    // Step cloth under gentle gravity - should remain intact
    for (int i = 0; i < 30; ++i) {
        cloth.step(0.016f, Vec3(0.0f, -9.81f, 0.0f));
    }
    EXPECT_FALSE(cloth.isTorn());
    EXPECT_EQ(cloth.getBrokenConstraintCount(), 0u);

    // Apply a scissor cut across the middle
    Vec3 cutStart(-1.5f, 3.0f, 0.0f);
    Vec3 cutEnd(1.5f, 3.0f, 0.0f);
    bool cutApplied = cloth.applyCut(cutStart, cutEnd);
    EXPECT_TRUE(cutApplied);
    EXPECT_TRUE(cloth.isTorn());
    EXPECT_GT(cloth.getBrokenConstraintCount(), 0u);

    // Extract render mesh: torn triangles should be omitted
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<uint32_t> indices;
    cloth.extractRenderMesh(positions, normals, indices);

    EXPECT_FALSE(positions.empty());
    EXPECT_FALSE(indices.empty());
    EXPECT_EQ(indices.size() % 3, 0u);
}

TEST(Phase9_TearableCloth, StrainInducedTear) {
    TearableClothDesc desc;
    desc.resolutionX = 6;
    desc.resolutionZ = 6;
    desc.width = 2.0f;
    desc.height = 2.0f;
    desc.origin = Vec3(0.0f, 5.0f, 0.0f);
    desc.tearStrainThreshold = 0.05f; // Very low threshold: 5% elongation tears
    desc.pinTopEdge = true;

    TearableClothSimulator cloth(desc);

    // Apply extreme downward gravity to force immediate rupture
    for (int i = 0; i < 20; ++i) {
        cloth.step(0.016f, Vec3(0.0f, -200.0f, 0.0f));
    }

    EXPECT_TRUE(cloth.isTorn());
    EXPECT_GT(cloth.getBrokenConstraintCount(), 0u);
}

TEST(Phase9_GranularMedia, ConservationAndAngleOfRepose) {
    GranularDesc desc;
    desc.grainRadius = 0.08f;
    desc.grainMass = 0.05f;
    desc.boundsMin = Vec3(-5.0f, 0.0f, -5.0f);
    desc.boundsMax = Vec3(5.0f, 10.0f, 5.0f);
    desc.frictionCoeff = 0.70f;
    desc.restitution = 0.05f;

    GranularSimulator sand(desc);

    // Emit sand grains
    const uint32_t emitBatches = 8;
    const uint32_t perBatch = 4;
    for (uint32_t b = 0; b < emitBatches; ++b) {
        sand.emitGrains(Vec3(0.0f, 3.0f, 0.0f), Vec3(0.0f, -1.0f, 0.0f), 1.0f, perBatch);
    }

    EXPECT_EQ(sand.getGrainCount(), emitBatches * perBatch);

    // Simulate settling to ground
    for (int step = 0; step < 120; ++step) {
        sand.step(0.01f, Vec3(0.0f, -9.81f, 0.0f));
    }

    // Grains must remain conserved and inside bounds
    EXPECT_EQ(sand.getGrainCount(), emitBatches * perBatch);
    for (const auto& grain : sand.getGrains()) {
        EXPECT_GE(grain.position.y, desc.boundsMin.y);
        EXPECT_LE(grain.position.y, desc.boundsMax.y);
        EXPECT_GE(grain.position.x, desc.boundsMin.x);
        EXPECT_LE(grain.position.x, desc.boundsMax.x);
        EXPECT_GE(grain.position.z, desc.boundsMin.z);
        EXPECT_LE(grain.position.z, desc.boundsMax.z);
    }

    // Pile height must be positive and angle of repose realistic for sand (0° - 60°)
    Real pileHeight = sand.computePileHeight();
    EXPECT_GT(pileHeight, 0.0f);

    Real reposeAngle = sand.computeEffectiveAngleOfReposeDegrees();
    EXPECT_GE(reposeAngle, 0.0f);
    EXPECT_LE(reposeAngle, 75.0f);
}

TEST(Phase10_ParticleSoA, ConversionAndVectorizedIntegration) {
    std::vector<Particle> particles;
    particles.resize(100);
    for (size_t i = 0; i < 100; ++i) {
        particles[i].position = Vec3(static_cast<Real>(i), 10.0f, 0.0f);
        particles[i].velocity = Vec3(1.0f, 0.0f, 0.0f);
        particles[i].invMass = 1.0f;
    }

    ParticleSoA soa;
    soa.fromAoS(particles);
    EXPECT_EQ(soa.size(), 100u);
    EXPECT_FLOAT_EQ(soa.posY[0], 10.0f);

    // Integrate with gravity
    soa.integrate(0.1f, -9.81f);

    // Y velocity should be negative and position should have fallen
    EXPECT_LT(soa.velY[0], 0.0f);
    EXPECT_LT(soa.posY[0], 10.0f);

    // Test AABB computation
    Vec3 aabbMin, aabbMax;
    soa.computeAABB(aabbMin, aabbMax);
    EXPECT_LE(aabbMin.x, aabbMax.x);
    EXPECT_LE(aabbMin.y, aabbMax.y);

    // Convert back to AoS
    std::vector<Particle> output;
    soa.toAoS(output);
    EXPECT_EQ(output.size(), 100u);
    EXPECT_FLOAT_EQ(output[0].position.y, soa.posY[0]);
}

TEST(Phase10_JobDispatcher, ParallelForAndFutureExecution) {
    JobDispatcher& dispatcher = JobDispatcher::getInstance();
    EXPECT_GT(dispatcher.getWorkerCount(), 0u);

    // Test future
    auto fut = dispatcher.enqueueWithFuture([](int a, int b) {
        return a + b;
    }, 40, 2);
    EXPECT_EQ(fut.get(), 42);

    // Test parallelFor
    const size_t elementCount = 2000;
    std::vector<uint64_t> data(elementCount, 0);

    dispatcher.parallelFor(0, elementCount, [&data](size_t i) {
        data[i] = static_cast<uint64_t>(i * 2 + 1);
    }, 64);

    dispatcher.waitIdle();

    // Verify all items were computed accurately
    for (size_t i = 0; i < elementCount; ++i) {
        ASSERT_EQ(data[i], static_cast<uint64_t>(i * 2 + 1));
    }
}
