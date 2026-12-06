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
#include "Luma/Fluid/Ocean/OceanSpectrum.h"
#include "Luma/Fluid/Ocean/OceanSurface.h"
#include "Luma/Fluid/Ocean/FluidOceanService.h"
#include "Luma/Fluid/ShallowWater/ShallowWaterService.h"
#include "Luma/Fluid/ShallowWater/ShallowWaterSolver.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include <complex>
#include <vector>
#include "Luma/Scene/Components.h"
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

TEST_CASE("Ocean CPU surface matches a direct sum of the GPU spectrum", "[fluid][ocean]") {
    OceanSpectrumSettings settings;
    settings.windSpeed = 12.0f;
    settings.swellHeight = 1.5f;
    std::vector<f32> h0;
    GenerateOceanSpectrum(settings, h0);
    REQUIRE(h0.size() == static_cast<size_t>(kOceanCascades) * kOceanResolution * kOceanResolution * 4);
    // Keep only cascade 0 so grid-aligned samples are exact (no bilinear mix).
    const size_t perCascade = static_cast<size_t>(kOceanResolution) * kOceanResolution * 4;
    std::fill(h0.begin() + perCascade, h0.end(), 0.0f);

    OceanSurface surface;
    surface.SetSpectrum(h0, 0.0f);
    const f32 time = 3.7f;
    surface.Evaluate(time, 0.0f);
    REQUIRE(surface.Valid());

    constexpr u32 N = kOceanResolution, M = OceanSurface::kResolution, offset = (N - M) / 2;
    const f32 L = kOceanCascadeLengths[0];
    const f32 dk = 2.0f * 3.14159265358979f / L;
    f32 maxHeight = 0.0f;
    for (u32 n : {0u, 17u, 64u, 101u}) {
        const u32 nz = (n * 7u + 3u) % M;
        const f32 px = static_cast<f32>(n) * L / M, pz = static_cast<f32>(nz) * L / M;
        double direct = 0.0;
        for (u32 y = 1; y < M; ++y)
            for (u32 x = 1; x < M; ++x) {
                const f32* e = &h0[((static_cast<size_t>(y) + offset) * N + x + offset) * 4];
                const f32 kx = (static_cast<f32>(x) - M / 2.0f) * dk, kz = (static_cast<f32>(y) - M / 2.0f) * dk;
                const f32 k = std::sqrt(kx * kx + kz * kz);
                if (k < 1e-6f) continue;
                const f32 phase = OceanDispersion(k, 0.0f) * time;
                const std::complex<double> rot{std::cos(phase), std::sin(phase)};
                const std::complex<double> h = std::complex<double>{e[0], e[1]} * rot +
                                               std::complex<double>{e[2], e[3]} * std::conj(rot);
                const double a = kx * px + kz * pz;
                direct += (h * std::complex<double>{std::cos(a), std::sin(a)}).real();
            }
        // Displacement() samples the field at xz - L/(2N), so offset the query.
        const f32 sampled = surface.Displacement(px + L / (2.0f * N), pz + L / (2.0f * N)).y;
        CHECK(sampled == Catch::Approx(direct).margin(1e-3));
        maxHeight = std::max(maxHeight, std::abs(sampled));
    }
    CHECK(maxHeight > 0.05f);  // a real sea, not a flat plane
}

TEST_CASE("Ocean service owns the clock and samples heights", "[fluid][ocean]") {
    Scene scene;
    Entity ocean = scene.CreateEntity("Ocean");
    scene.Registry().get<TransformComponent>(ocean).position = {0.0f, 2.0f, 0.0f};
    auto& oc = scene.Registry().emplace<FluidOceanComponent>(ocean);
    oc.timeScale = 2.0f;
    FluidOceanService service;
    service.Tick(scene, 0.5f, false);
    REQUIRE(service.Active());
    CHECK(service.Time() == Catch::Approx(1.0f));
    CHECK(service.WaterLevel() == Catch::Approx(2.0f));
    CHECK_FALSE(service.Spectrum().empty());
    const u64 key = service.SpectrumKey();
    oc.windSpeed = 20.0f;
    service.Tick(scene, 0.5f, false);
    CHECK(service.SpectrumKey() != key);
    f32 y = 0.0f;
    CHECK_FALSE(service.SampleHeight(0.0f, 0.0f, y));  // surface evaluated only with bodies in play
}

TEST_CASE("Water interaction objects disturb the ocean and splash on entry", "[fluid][ocean]") {
    Scene scene;
    const Entity sea = scene.CreateEntity("Ocean");
    auto& oc = scene.Registry().emplace<FluidOceanComponent>(sea);
    oc.windSpeed = 0.5f;  // nearly flat: the test is about the contact logic
    const Entity rock = scene.CreateEntity("Rock");
    auto& interaction = scene.Registry().emplace<FluidWaterInteractionComponent>(rock);
    interaction.radius = 0.4f;
    auto& tf = scene.Registry().get<TransformComponent>(rock);
    tf.position = {0.0f, 3.0f, 0.0f};

    FluidOceanService service;
    service.Tick(scene, 0.1f, true);  // above the water: no contact yet
    CHECK(service.WakeSources().empty());
    CHECK(service.Impacts().empty());
    CHECK_FALSE(interaction.inWater);

    tf.position = {0.0f, 0.0f, 0.0f};  // dropped 3 m in 0.1 s: hits the water at ~30 m/s
    service.Tick(scene, 0.1f, true);
    CHECK(interaction.inWater);
    REQUIRE(service.Impacts().size() == 1);
    CHECK(service.Impacts()[0].radius == Catch::Approx(0.4f));
    CHECK(service.Impacts()[0].strength > 0.5f);
    REQUIRE(service.WakeSources().size() == 1);  // half under: cuts the surface
    CHECK(service.WakeSources()[0].velocity.y < -10.0f);

    service.Tick(scene, 0.1f, true);  // stays in: no second splash, impact ages
    CHECK(service.Impacts().size() == 1);
    CHECK(service.Impacts()[0].age == Catch::Approx(0.1f));
    CHECK(service.WakeSources()[0].velocity.y == Catch::Approx(0.0f));

    interaction.splashStrength = 0.0f;
    tf.position = {0.0f, 3.0f, 0.0f};
    service.Tick(scene, 0.1f, true);
    tf.position = {0.0f, 0.0f, 0.0f};
    service.Tick(scene, 0.1f, true);
    CHECK(service.Impacts().size() == 1);  // splash off: no new impact

    service.Tick(scene, 0.1f, false);  // play ended
    CHECK(service.Impacts().empty());
    CHECK(service.WakeSources().empty());
}

namespace {
ShallowWaterGrid SweGrid(u32 nx, u32 nz, f32 dx) {
    ShallowWaterGrid g;
    g.nx = nx;
    g.nz = nz;
    g.cellSize = dx;
    g.origin = {0.0f, 0.0f};
    return g;
}
}  // namespace

TEST_CASE("Shallow water: a lake at rest over a bumpy bed stays at rest", "[fluid][shallow]") {
    const ShallowWaterGrid g = SweGrid(32, 24, 0.25f);
    std::vector<f32> bed(g.Cells());
    std::vector<Math::Vec3> state(g.Cells());
    for (u32 j = 0; j < g.nz; ++j)
        for (u32 i = 0; i < g.nx; ++i) {
            const usize k = g.Index(i, j);
            bed[k] = 0.3f * std::sin(0.7f * i) * std::cos(0.5f * j) + ((i == 10 && j == 10) ? 1.5f : 0.0f);
            state[k] = {std::max(1.0f - bed[k], 0.0f), 0.0f, 0.0f};  // still level y = 1 (the spike is dry)
        }
    ShallowWaterSolver solver;
    solver.Reset(g, bed, state);
    ShallowWaterParams params;
    solver.Advance(3.0f, params, {}, {}, 4096);
    f32 maxSpeed = 0.0f, maxLevelError = 0.0f;
    for (u32 j = 0; j < g.nz; ++j)
        for (u32 i = 0; i < g.nx; ++i) {
            const usize k = g.Index(i, j);
            if (solver.State()[k].x <= ShallowWaterSolver::kDryDepth) continue;
            const Math::Vec2 v = solver.Velocity(i, j);
            maxSpeed = std::max(maxSpeed, std::sqrt(v.x * v.x + v.y * v.y));
            maxLevelError = std::max(maxLevelError, std::abs(solver.State()[k].x + bed[k] - 1.0f));
        }
    CHECK(maxSpeed < 1e-3f);
    CHECK(maxLevelError < 1e-3f);
}

TEST_CASE("Shallow water: a dam break conserves volume between walls and runs at the Ritter speed",
          "[fluid][shallow]") {
    const ShallowWaterGrid g = SweGrid(400, 3, 0.05f);  // 20 m channel
    std::vector<f32> bed(g.Cells(), 0.0f);
    std::vector<Math::Vec3> state(g.Cells());
    const f32 h0 = 1.0f;
    for (u32 j = 0; j < g.nz; ++j)
        for (u32 i = 0; i < g.nx; ++i)
            state[g.Index(i, j)] = {i < 200 ? h0 : 0.0f, 0.0f, 0.0f};  // dam at x = 10 m, dry downstream
    ShallowWaterSolver solver;
    solver.Reset(g, bed, state);
    const f32 v0 = solver.Volume();
    ShallowWaterParams params;
    params.manning = 0.0f;  // frictionless: the analytic Ritter solution
    const f32 t = 1.0f;
    solver.Advance(t, params, {}, {}, 4096);
    CHECK(solver.Volume() == Catch::Approx(v0).epsilon(1e-4));
    // Ritter: dry front at x0 + 2 sqrt(g h0) t (~6.26 m); numerical diffusion
    // trims the thin tip, so look for the last cell with 1 cm of water.
    f32 front = 0.0f;
    for (u32 i = 0; i < g.nx; ++i)
        if (solver.Depth(i, 1) > 0.01f) front = (i + 0.5f) * g.cellSize - 10.0f;
    const f32 ritter = 2.0f * std::sqrt(9.81f * h0) * t;
    CHECK(front > 0.7f * ritter);
    CHECK(front < 1.05f * ritter);
    // Depth at the dam stays (4/9) h0 in the Ritter solution.
    CHECK(solver.Depth(200, 1) == Catch::Approx(4.0f / 9.0f * h0).margin(0.04f));
}

TEST_CASE("Shallow water: inflows add their volume, drains and open edges remove water", "[fluid][shallow]") {
    const ShallowWaterGrid g = SweGrid(40, 40, 0.25f);  // 10 x 10 m
    std::vector<f32> bed(g.Cells(), 0.0f);
    std::vector<Math::Vec3> state(g.Cells(), Math::Vec3{0.2f, 0.0f, 0.0f});
    ShallowWaterSolver solver;
    ShallowWaterParams params;
    solver.Reset(g, bed, state);
    const f32 v0 = solver.Volume();
    ShallowWaterSource inflow;
    inflow.centre = {5.0f, 5.0f};
    inflow.halfExtents = {0.6f, 0.4f};
    inflow.rate = 0.5f;  // m^3/s
    solver.Advance(2.0f, params, {inflow}, {}, 4096);
    CHECK(solver.Volume() == Catch::Approx(v0 + 1.0f).epsilon(0.01));

    ShallowWaterSource drain;
    drain.centre = {5.0f, 5.0f};
    drain.halfExtents = {1.0f, 1.0f};
    drain.rate = 4.0f;
    drain.drain = true;
    const f32 v1 = solver.Volume();
    solver.Advance(2.0f, params, {drain}, {}, 4096);
    CHECK(solver.Volume() < v1 * 0.95f);

    solver.Reset(g, bed, state);
    params.openEdges = kShallowEdgePosX;
    std::vector<Math::Vec3> flowing(g.Cells(), Math::Vec3{0.2f, 0.2f * 1.0f, 0.0f});  // 1 m/s towards +X
    solver.Reset(g, bed, flowing);
    solver.Advance(3.0f, params, {}, {}, 4096);
    CHECK(solver.Volume() < v0 * 0.9f);  // leaves through the open +X edge
}

TEST_CASE("Shallow water: an obstacle raises the water upstream of it", "[fluid][shallow]") {
    const ShallowWaterGrid g = SweGrid(120, 20, 0.1f);  // 12 x 2 m channel, flow +X
    auto run = [&](bool sill, f32& upstreamLevel, f32& downstreamSpeed) {
        std::vector<f32> bed(g.Cells(), 0.0f);
        if (sill)
            for (u32 j = 0; j < g.nz; ++j)
                for (u32 i = 70; i < 74; ++i) bed[g.Index(i, j)] = 0.15f;  // sill across the channel
        std::vector<Math::Vec3> state(g.Cells());
        for (usize k = 0; k < g.Cells(); ++k) state[k] = {std::max(0.3f - bed[k], 0.0f), 0.0f, 0.0f};
        ShallowWaterSolver solver;
        solver.Reset(g, bed, state);
        ShallowWaterParams params;
        params.openEdges = kShallowEdgePosX;
        ShallowWaterSource inflow;
        inflow.centre = {0.3f, 1.0f};
        inflow.halfExtents = {0.3f, 1.0f};
        inflow.rate = 0.3f;
        inflow.velocity = {0.5f, 0.0f};
        solver.Advance(15.0f, params, {inflow}, {}, 20000);
        for (const Math::Vec3& s : solver.State()) REQUIRE(std::isfinite(s.x));
        upstreamLevel = solver.Depth(50, 10) + bed[g.Index(50, 10)];
        downstreamSpeed = solver.Velocity(100, 10).x;
    };
    f32 freeLevel = 0.0f, freeSpeed = 0.0f, sillLevel = 0.0f, sillSpeed = 0.0f;
    run(false, freeLevel, freeSpeed);
    run(true, sillLevel, sillSpeed);
    CHECK(sillLevel > freeLevel + 0.02f);  // backed up behind the sill
    CHECK(sillSpeed > 0.1f);               // and flows on past it
    CHECK(freeSpeed > 0.1f);
}

TEST_CASE("Shallow water service rasterizes static colliders and samples the surface", "[fluid][shallow]") {
    Scene scene;
    const Entity water = scene.CreateEntity("River");
    auto& c = scene.Registry().emplace<FluidShallowWaterComponent>(water);
    c.shape = static_cast<u32>(ShallowWaterShape::Rectangle);
    c.size = {8.0f, 8.0f};
    c.cellSize = 0.25f;
    c.initialDepth = 0.5f;
    const Entity rock = scene.CreateEntity("Rock");
    scene.Registry().get<TransformComponent>(rock).position = {2.0f, 0.0f, 0.0f};
    scene.Registry().emplace<BoxColliderComponent>(rock).halfExtents = {0.5f, 1.0f, 0.5f};
    const Entity crate = scene.CreateEntity("Crate");  // dynamic: not part of the bed
    scene.Registry().get<TransformComponent>(crate).position = {-2.0f, 0.0f, 0.0f};
    scene.Registry().emplace<BoxColliderComponent>(crate);
    scene.Registry().emplace<RigidBodyComponent>(crate).motionType = BodyMotionType::Dynamic;

    ShallowWaterService service;
    service.Sync(scene, 0.1f);
    REQUIRE(service.Regions().size() == 1);
    const ShallowWaterRegion& r = service.Regions()[0];
    const ShallowWaterGrid& g = r.grid;
    REQUIRE(g.nx == 32);
    auto cellAt = [&](f32 x, f32 z) {
        const u32 i = static_cast<u32>(std::lround((x - g.origin.x) / g.cellSize));
        const u32 j = static_cast<u32>(std::lround((z - g.origin.y) / g.cellSize));
        return g.Index(i, j);
    };
    CHECK(r.bed[cellAt(2.1f, 0.1f)] == Catch::Approx(1.0f));    // rock top
    CHECK(r.bed[cellAt(-1.9f, 0.1f)] == Catch::Approx(0.0f));   // dynamic crate ignored
    CHECK(r.initialState[cellAt(2.1f, 0.1f)].x == 0.0f);        // rock is dry
    CHECK(r.initialState[cellAt(0.1f, 0.1f)].x == Catch::Approx(0.5f));
    CHECK(c.waterVolume == Catch::Approx(0.5f * 64.0f - 0.5f * 1.0f).epsilon(0.05));

    f32 y = 0.0f;
    Math::Vec3 v{};
    CHECK(service.Sample(0.0f, 0.0f, y, v));
    CHECK(y == Catch::Approx(0.5f));
    CHECK_FALSE(service.Sample(2.1f, 0.1f, y, v));  // dry rock
    CHECK_FALSE(service.Sample(20.0f, 0.0f, y, v));  // outside

    // A GPU read-back with a stale key is ignored; a current one is used.
    std::vector<Math::Vec4> back(g.Cells(), Math::Vec4{0.8f, 0.8f, 0.0f, 0.0f});
    service.SetReadback(r.identity, r.resetKey + 1, back.data(), back.size());
    CHECK_FALSE(service.Regions()[0].hasState);
    service.SetReadback(r.identity, r.resetKey, back.data(), back.size());
    CHECK(service.Regions()[0].hasState);
    CHECK(service.Sample(0.0f, 0.0f, y, v));
    CHECK(y == Catch::Approx(0.8f));
    CHECK(v.x == Catch::Approx(1.0f));

    // Moving the rock rebuilds the bed but keeps the water (no reset).
    const u64 resetKey = r.resetKey, bedKey = r.bedKey;
    scene.Registry().get<TransformComponent>(rock).position = {-1.0f, 0.0f, 2.0f};
    service.Sync(scene, 0.1f);
    CHECK(service.Regions()[0].resetKey == resetKey);
    CHECK(service.Regions()[0].bedKey != bedKey);
    CHECK(service.Regions()[0].hasState);
}

TEST_CASE("Shallow water spline shapes: a river channel and a lake basin", "[fluid][shallow]") {
    Scene scene;
    const Entity river = scene.CreateEntity("River");
    auto& rc = scene.Registry().emplace<FluidShallowWaterComponent>(river);
    rc.shape = static_cast<u32>(ShallowWaterShape::River);
    rc.splinePoints = {{-10.0f, 0.5f, 0.0f}, {0.0f, 0.25f, 0.0f}, {10.0f, 0.0f, 0.0f}};
    rc.width = 4.0f;
    rc.depth = 1.0f;
    rc.cellSize = 0.25f;
    rc.riverFlow = 2.0f;

    ShallowWaterService service;
    service.Sync(scene, 0.1f);
    REQUIRE(service.Regions().size() == 1);
    {
        const ShallowWaterRegion& r = service.Regions()[0];
        const ShallowWaterGrid& g = r.grid;
        auto cellAt = [&](f32 x, f32 z) {
            const u32 i = static_cast<u32>(std::lround((x - g.origin.x) / g.cellSize));
            const u32 j = static_cast<u32>(std::lround((z - g.origin.y) / g.cellSize));
            return g.Index(i, j);
        };
        // Grid covers the spline plus the channel; centre line is 1 m deep.
        CHECK(g.origin.x < -10.0f);
        CHECK(r.bed[cellAt(0.0f, 0.0f)] == Catch::Approx(0.25f - 1.0f).margin(0.05f));
        CHECK(r.initialState[cellAt(0.0f, 0.0f)].x == Catch::Approx(1.0f).margin(0.05f));
        // Banks shallower, outside the channel a dry wall.
        CHECK(r.initialState[cellAt(0.0f, 1.5f)].x < 0.6f);
        CHECK(r.initialState[cellAt(0.0f, 2.3f)].x == 0.0f);
        CHECK(r.bed[cellAt(0.0f, 2.3f)] > 10.0f);
        // The river's flow comes in at the first point and leaves at the last.
        REQUIRE(r.sources.size() == 2);
        CHECK_FALSE(r.sources[0].drain);
        CHECK(r.sources[0].rate == Catch::Approx(2.0f));
        CHECK(r.sources[0].centre.x == Catch::Approx(-10.0f));
        CHECK(r.sources[0].velocity.x > 0.0f);
        CHECK(r.sources[1].drain);
        CHECK(r.sources[1].centre.x == Catch::Approx(10.0f));
    }

    // Bending the spline rebuilds the shape and restarts the water.
    const u64 resetKey = service.Regions()[0].resetKey;
    scene.Registry().get<FluidShallowWaterComponent>(river).splinePoints[1] = {0.0f, 0.25f, 3.0f};
    service.Sync(scene, 0.1f);
    CHECK(service.Regions()[0].resetKey != resetKey);

    Scene lakeScene;
    const Entity lake = lakeScene.CreateEntity("Lake");
    lakeScene.Registry().get<TransformComponent>(lake).position = {0.0f, 2.0f, 0.0f};
    auto& lc = lakeScene.Registry().emplace<FluidShallowWaterComponent>(lake);
    lc.shape = static_cast<u32>(ShallowWaterShape::Lake);
    lc.splinePoints = {{-6.0f, 0.0f, -6.0f}, {6.0f, 0.0f, -6.0f}, {6.0f, 0.0f, 6.0f}, {-6.0f, 0.0f, 6.0f}};
    lc.depth = 3.0f;
    lc.shoreWidth = 2.0f;
    lc.cellSize = 0.25f;
    ShallowWaterService lakes;
    lakes.Sync(lakeScene, 0.1f);
    REQUIRE(lakes.Regions().size() == 1);
    const ShallowWaterRegion& r = lakes.Regions()[0];
    f32 y = 0.0f;
    Math::Vec3 v{};
    REQUIRE(lakes.Sample(0.0f, 0.0f, y, v));
    CHECK(y == Catch::Approx(2.0f));               // surface at the actor's height
    const auto& g = r.grid;
    const usize centre = g.Index(g.nx / 2, g.nz / 2);
    CHECK(r.initialState[centre].x == Catch::Approx(3.0f).margin(0.05f));  // full depth mid-lake
    CHECK(r.sources.empty());
    CHECK_FALSE(lakes.Sample(9.0f, 9.0f, y, v));   // outside the shoreline
    CHECK(lc.waterVolume > 100.0f);
}

TEST_CASE("Shallow water sources move, scale and rotate with their transform", "[fluid][shallow]") {
    Scene scene;
    const Entity water = scene.CreateEntity("Pool");
    auto& c = scene.Registry().emplace<FluidShallowWaterComponent>(water);
    c.shape = static_cast<u32>(ShallowWaterShape::Rectangle);
    c.size = {10.0f, 10.0f};
    c.cellSize = 0.25f;
    c.initialDepth = 0.2f;
    const Entity src = scene.CreateEntity("Source");
    auto& em = scene.Registry().emplace<FluidEmitterComponent>(src);
    em.radius = 0.5f;
    em.flowRate = 1.0f;
    em.initialVelocity = {2.0f, 0.0f, 0.0f};
    auto& tf = scene.Registry().get<TransformComponent>(src);
    tf.position = {1.0f, 0.0f, -2.0f};
    tf.scale = {3.0f, 1.0f, 1.0f};          // 3 m x 1 m inlet
    tf.rotationEuler = {0.0f, 90.0f, 0.0f};  // turned a quarter around Y

    ShallowWaterService service;
    service.Sync(scene, 0.1f);
    REQUIRE(service.Regions().size() == 1);
    const ShallowWaterRegion& r = service.Regions()[0];
    REQUIRE(r.sources.size() == 1);
    const ShallowWaterSource& s = r.sources[0];
    CHECK(s.centre.x == Catch::Approx(1.0f));
    CHECK(s.centre.y == Catch::Approx(-2.0f));
    CHECK(s.halfExtents.x == Catch::Approx(1.5f));
    CHECK(std::abs(s.axis.x) == Catch::Approx(0.0f).margin(1e-4));   // local X now along world Z
    CHECK(std::abs(s.axis.y) == Catch::Approx(1.0f).margin(1e-4));
    CHECK(std::abs(s.velocity.x) == Catch::Approx(0.0f).margin(1e-4));  // flow turned with it
    CHECK(std::abs(s.velocity.y) == Catch::Approx(2.0f).margin(1e-4));

    // Covered cells: a 1 m (x) by 3 m (z) footprint, and the solver adds
    // exactly rate x time over them.
    std::vector<u32> cells;
    ShallowWaterSourceCells(r.grid, s, cells);
    f32 minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (u32 k : cells) {
        const f32 x = r.grid.origin.x + (k % r.grid.nx) * r.grid.cellSize;
        const f32 z = r.grid.origin.y + (k / r.grid.nx) * r.grid.cellSize;
        minX = std::min(minX, x); maxX = std::max(maxX, x);
        minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
    }
    CHECK(maxX - minX < 1.01f);
    CHECK(maxZ - minZ > 2.7f);
    ShallowWaterSolver solver;
    std::vector<Math::Vec3> state(r.grid.Cells(), Math::Vec3{0.2f, 0.0f, 0.0f});
    solver.Reset(r.grid, r.bed, state);
    const f32 v0 = solver.Volume();
    solver.Advance(2.0f, r.params, r.sources, {}, 4096);
    CHECK(solver.Volume() == Catch::Approx(v0 + 2.0f).epsilon(0.01));
}
