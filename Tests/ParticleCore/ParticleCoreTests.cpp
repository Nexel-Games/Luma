#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/ParticleCore/ParticleCoreTypes.h"

using namespace Luma;
using namespace Luma::ParticleCore;

TEST_CASE("ParticleCore layout, generational pool, RNG, spatial hash, and bounded events", "[particlecore]") {
    ParticleLayout layout;
    const u32 posAttr = layout.AddAttribute("Particles.Position", AttributeType::Vec3);
    const u32 ageAttr = layout.AddAttribute("Particles.Age", AttributeType::Float);
    REQUIRE(layout.StrideBytes() == 16);
    REQUIRE(layout.EstimateMemoryBytes(1000) == 16000);
    REQUIRE(layout.FindAttribute("Particles.Position") == static_cast<i32>(posAttr));

    ParticleStorage storage;
    storage.Initialize(layout, 4);
    REQUIRE(storage.Capacity() == 4);
    REQUIRE(storage.ActiveCount() == 0);

    ParticleID p0 = storage.Allocate();
    ParticleID p1 = storage.Allocate();
    REQUIRE(p0.IsValid());
    REQUIRE(p1.IsValid());
    REQUIRE(storage.ActiveCount() == 2);

    storage.Vec3Data(posAttr)[p0.index] = {1.0f, 2.0f, 3.0f};
    storage.FloatData(ageAttr)[p0.index] = 0.5f;

    // Free p0 and verify old ParticleID does not alias reused slot
    storage.Free(p0);
    REQUIRE(!storage.IsAlive(p0));
    REQUIRE(storage.ActiveCount() == 1);

    ParticleID p0Reused = storage.Allocate();
    REQUIRE(p0Reused.index == p0.index);
    REQUIRE(p0Reused.generation > p0.generation);
    REQUIRE(!storage.IsAlive(p0));
    REQUIRE(storage.IsAlive(p0Reused));

    // Capacity overflow tracking (p1, p0Reused, p2, p3 = 4 active)
    ParticleID p2 = storage.Allocate();
    ParticleID p3 = storage.Allocate();
    ParticleID overflow = storage.Allocate();
    REQUIRE(p2.IsValid());
    REQUIRE(p3.IsValid());
    REQUIRE(!overflow.IsValid());
    REQUIRE(storage.Stats().droppedSpawns == 1);

    // Deterministic RNG
    ParticleRandom rngA(42), rngB(42);
    REQUIRE(rngA.NextU32() == rngB.NextU32());
    REQUIRE(rngA.Range(1.0f, 5.0f) == Catch::Approx(rngB.Range(1.0f, 5.0f)));

    // Spatial hash grid
    SpatialHashGrid grid;
    grid.Clear(2.0f);
    grid.Insert(0, {0.5f, 0.5f, 0.5f});
    grid.Insert(1, {10.0f, 0.5f, 0.5f});
    std::vector<u32> neighbors;
    grid.QueryRadius({0.6f, 0.5f, 0.5f}, 1.5f, neighbors);
    REQUIRE(neighbors.size() == 1);
    REQUIRE(neighbors[0] == 0);

    // Bounded event queue
    BoundedEventQueue<u32> q(2);
    REQUIRE(q.Push(10));
    REQUIRE(q.Push(20));
    REQUIRE(!q.Push(30));
    REQUIRE(q.DroppedCount() == 1);
    std::vector<u32> drained;
    q.Drain(drained);
    REQUIRE(drained.size() == 2);
}
