#include <cmath>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/Fluid/FluidKernels.h"
#include "Luma/Fluid/FluidMaterial.h"
#include "Luma/Fluid/FluidParticlePool.h"
#include "Luma/Fluid/FluidSimulationConfig.h"
#include "Luma/Fluid/FluidSpatialGrid.h"
#include "Luma/Fluid/Solvers/CPUReferenceSolver.h"
#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Fluid/Runtime/FluidSimulationService.h"
#include "Luma/Scene/Scene.h"

using namespace Luma;
using namespace Luma::Fluid;

TEST_CASE("Fluid grid and pool preserve their core contracts", "[fluid][core]") {
    FluidParticlePool pool;
    pool.Reset(2);
    REQUIRE(pool.Add({-0.1f, 0.0f, 0.0f}, {}, 1.0f, 2, 3, 11) == 0);
    REQUIRE(pool.Add({ 0.1f, 0.0f, 0.0f}, {}, 1.0f, 2, 3, 12) == 1);
    REQUIRE(pool.Add({}, {}, 1.0f, 0, 0, 13) == -1);
    pool.SwapErase(0);
    REQUIRE(pool.activeCount == 1);
    REQUIRE(pool.id[0] == 12);

    FluidSpatialGrid grid;
    grid.Reset(0.2f);
    grid.Build(pool.position.data(), pool.activeCount);
    REQUIRE(grid.ActiveCellCount() == 1);
    REQUIRE(grid.NeighborCount(pool.position[0]) == 1);
    REQUIRE(FluidSpatialGrid::PackCell(-1, 0, 1) != FluidSpatialGrid::PackCell(0, 0, 1));
}

TEST_CASE("Fluid material and config retain valid values", "[fluid][core]") {
    FluidMaterial source;
    source.name = "Test liquid";
    source.viscosity = 0.4f;
    FluidMaterial restored;
    REQUIRE(FluidMaterial::FromSerial(source.ToSerial(), restored));
    REQUIRE(restored.name == "Test liquid");
    REQUIRE(restored.viscosity == Catch::Approx(0.4f));

    FluidSimulationConfig config;
    config.smoothingRadius = 0.001f;
    config.maxParticles = 1;
    config.Sanitize();
    REQUIRE(config.Validate());
    REQUIRE(config.smoothingRadius == FluidSimulationConfig::kMinSmoothingRadius);
    REQUIRE(config.maxParticles == 1024);
}

TEST_CASE("CPU fluid reference solver keeps a rest lattice finite", "[fluid][solver]") {
    FluidSimulationConfig config;
    config.maxParticles = 1024;
    config.enableGravity = false;
    config.enableCollision = false;
    config.solverIterations = 4;
    config.substeps = 1;

    FluidMaterial material;
    material.viscosity = 0.0f;
    CPUReferenceSolver solver;
    REQUIRE(solver.Initialize(config, material));

    FluidDomain domain;
    domain.config = config;
    domain.pool.Reset(config.maxParticles);
    const f32 mass = config.EffectiveMass();
    for (i32 z = -1; z <= 1; ++z) {
        for (i32 y = -1; y <= 1; ++y) {
            for (i32 x = -1; x <= 1; ++x) {
                REQUIRE(domain.pool.Add({x * config.particleSpacing, y * config.particleSpacing,
                                         z * config.particleSpacing}, {}, mass, 0, 0,
                                        domain.nextId++) >= 0);
            }
        }
    }
    FluidComputeContext context;
    for (u32 step = 0; step < 8; ++step) solver.ScheduleSubstep(domain, context, 1.0f / 60.0f);

    for (u32 i = 0; i < domain.pool.activeCount; ++i) {
        const Math::Vec3 p = domain.pool.position[i];
        REQUIRE(std::isfinite(p.x));
        REQUIRE(std::isfinite(p.y));
        REQUIRE(std::isfinite(p.z));
        REQUIRE(std::isfinite(domain.pool.density[i]));
    }
    REQUIRE(solver.LastGuardEvents() == 0);
    REQUIRE(solver.RestDensitySolved() > 0.0f);
}

TEST_CASE("Fluid authoring edits reseed the GPU source domain", "[fluid][scene]") {
    Scene scene;
    const Entity entity = scene.CreateEntity("Fluid");
    auto& component = scene.Registry().emplace<FluidDomainComponent>(entity);
    FluidSimulationService service;
    service.SetComputeEnabled(true);
    service.Tick(scene, 1.0f / 60.0f);

    std::vector<FluidDomainSnapshot> snapshots;
    service.CollectDomainSnapshots(scene, snapshots);
    REQUIRE(snapshots.size() == 1);
    const u64 firstIdentity = snapshots.front().identity;
    const u32 firstCount = snapshots.front().count;
    REQUIRE(firstCount > 0);

    component.particleSpacing = 0.2f;
    service.Tick(scene, 1.0f / 60.0f);
    snapshots.clear();
    service.CollectDomainSnapshots(scene, snapshots);
    REQUIRE(snapshots.size() == 1);
    CHECK(snapshots.front().identity != firstIdentity);
    CHECK(snapshots.front().count < firstCount);
    CHECK(snapshots.front().spacing == Catch::Approx(0.2f));

    const u64 secondIdentity = snapshots.front().identity;
    scene.Registry().get<TransformComponent>(entity).position.y = 3.0f;
    service.Tick(scene, 1.0f / 60.0f);
    snapshots.clear();
    service.CollectDomainSnapshots(scene, snapshots);
    REQUIRE(snapshots.size() == 1);
    CHECK(snapshots.front().identity != secondIdentity);
    CHECK(snapshots.front().boundsMin.y == Catch::Approx(1.0f));
}
