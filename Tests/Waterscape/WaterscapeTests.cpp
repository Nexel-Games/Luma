#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/API/Context.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Waterscape/Actors/WaterActors.h"
#include "Luma/Waterscape/Assets/WaterAssets.h"
#include "Luma/Waterscape/Components/WaterComponents.h"
#include "Luma/Waterscape/Components/WaterReflection.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"

using namespace Luma;
using namespace Luma::Waterscape;

TEST_CASE("Waterscape assets serialize and convert to CRXSH GerstnerWaveField", "[waterscape][assets]") {
    WaterBodySettings bodySettings;
    bodySettings.waterLevel = 4.5f;
    bodySettings.density = 1025.0f;
    WaterBodySettings bodyOut;
    REQUIRE(WaterBodySettings::FromSerial(bodySettings.ToSerial(), bodyOut));
    REQUIRE(bodyOut.waterLevel == Catch::Approx(4.5f));
    REQUIRE(bodyOut.density == Catch::Approx(1025.0f));

    WaterWaveAsset wave;
    wave.waveAmplitude = 0.6f;
    wave.waveFrequency = 0.2f;
    WaterWaveAsset waveOut;
    REQUIRE(WaterWaveAsset::FromSerial(wave.ToSerial(), waveOut));
    REQUIRE(waveOut.waveAmplitude == Catch::Approx(0.6f));
    auto gdesc = waveOut.ToGerstnerFieldDesc(2.0f, 1.0f);
    REQUIRE(gdesc.baseWaterHeight == Catch::Approx(2.0f));
    REQUIRE(!gdesc.waves.empty());

    WaterSurfaceProfile surf;
    WaterSurfaceProfile surfOut;
    REQUIRE(WaterSurfaceProfile::FromSerial(surf.ToSerial(), surfOut));
    REQUIRE(surfOut.refractionIndex == Catch::Approx(1.333f));

    WaterFlowProfile flow;
    flow.flowSpeed = 3.2f;
    WaterFlowProfile flowOut;
    REQUIRE(WaterFlowProfile::FromSerial(flow.ToSerial(), flowOut));
    REQUIRE(flowOut.flowSpeed == Catch::Approx(3.2f));

    BuoyancySettings buoy;
    buoy.maxBuoyancyForce = 12345.0f;
    BuoyancySettings buoyOut;
    REQUIRE(BuoyancySettings::FromSerial(buoy.ToSerial(), buoyOut));
    REQUIRE(buoyOut.maxBuoyancyForce == Catch::Approx(12345.0f));
}

TEST_CASE("Waterscape spawns all 7 required actors and registers all 9 components", "[waterscape][actors]") {
    ComponentRegistry compReg;
    auto compTokens = RegisterWaterComponents(compReg);
    REQUIRE(compReg.Find("WaterBody") != nullptr);
    REQUIRE(compReg.Find("WaterSurface") != nullptr);
    REQUIRE(compReg.Find("WaterSpline") != nullptr);
    REQUIRE(compReg.Find("Buoyancy") != nullptr);
    REQUIRE(compReg.Find("WaterInteraction") != nullptr);
    REQUIRE(compReg.Find("WaterFlow") != nullptr);
    REQUIRE(compReg.Find("Swimming") != nullptr);
    REQUIRE(compReg.Find("UnderwaterEffects") != nullptr);
    REQUIRE(compReg.Find("WaterExclusionVolume") != nullptr);

    EntityTemplateRegistry tmplReg;
    auto tmplTokens = RegisterWaterActorTemplates(tmplReg);
    REQUIRE(tmplReg.All().size() == 7);

    Scene scene;
    Entity ocean = SpawnWaterBodyOcean(scene, "Ocean", {0.0f, 0.0f, 0.0f});
    Entity lake = SpawnWaterBodyLake(scene, "Lake", {200.0f, 5.0f, 0.0f});
    Entity river = SpawnWaterBodyRiver(scene, "River", {400.0f, 2.0f, 0.0f});
    Entity pond = SpawnWaterBodyPond(scene, "Pond", {-200.0f, 1.0f, 0.0f});
    Entity custom = SpawnWaterBodyCustom(scene, "Custom", {0.0f, 0.0f, 200.0f});
    Entity volume = SpawnWaterVolume(scene, "Volume", {0.0f, -10.0f, -200.0f});
    Entity excl = SpawnWaterExclusionVolume(scene, "Excl", {10.0f, 0.0f, 10.0f});

    REQUIRE(scene.Registry().all_of<WaterBodyComponent, WaterSurfaceComponent>(ocean));
    REQUIRE(scene.Registry().all_of<WaterBodyComponent>(lake));
    REQUIRE(scene.Registry().all_of<WaterBodyComponent, WaterSplineComponent, WaterFlowComponent>(river));
    REQUIRE(scene.Registry().all_of<WaterBodyComponent>(pond));
    REQUIRE(scene.Registry().all_of<WaterBodyComponent>(custom));
    REQUIRE(scene.Registry().all_of<WaterBodyComponent, UnderwaterEffectsComponent>(volume));
    REQUIRE(scene.Registry().all_of<WaterExclusionVolumeComponent>(excl));
}

TEST_CASE("Waterscape buoyancy uses CRXSH physics and never applies unconditional upward force", "[waterscape][physics]") {
    Scene scene;
    PhysicsSceneSystem phys;
    WaterscapeSystem waterSys;

    Entity lake = SpawnWaterBodyLake(scene, "TestLake", {0.0f, 0.0f, 0.0f});
    auto& wb = scene.Registry().get<WaterBodyComponent>(lake);
    wb.waveAmplitude = 0.0f;  // flat water at y = 0

    // 1. Body ABOVE water: must receive 0 buoyancy force!
    Entity airCrate = scene.CreateEntity("AirCrate");
    scene.Registry().get<TransformComponent>(airCrate).position = {0.0f, 5.0f, 0.0f};
    auto& airRb = scene.Registry().emplace<RigidBodyComponent>(airCrate);
    airRb.mass = 50.0f;
    scene.Registry().emplace<BoxColliderComponent>(airCrate).halfExtents = {0.5f, 0.5f, 0.5f};
    scene.Registry().emplace<BuoyancyComponent>(airCrate);

    // 2. Body SUBMERGED in water: must receive upward Archimedes force clamped by maxBuoyancyForce!
    Entity waterCrate = scene.CreateEntity("WaterCrate");
    scene.Registry().get<TransformComponent>(waterCrate).position = {2.0f, -1.0f, 0.0f};
    auto& waterRb = scene.Registry().emplace<RigidBodyComponent>(waterCrate);
    waterRb.mass = 50.0f;
    scene.Registry().emplace<BoxColliderComponent>(waterCrate).halfExtents = {0.5f, 0.5f, 0.5f};
    auto& buoy = scene.Registry().emplace<BuoyancyComponent>(waterCrate);
    buoy.pontoonRadii = {0.5f};
    buoy.maxBuoyancyForce = 20000.0f;

    // 3. Body inside WaterExclusionVolume: must receive 0 buoyancy force!
    Entity excl = SpawnWaterExclusionVolume(scene, "DryRoom", {10.0f, -1.0f, 10.0f});
    scene.Registry().get<WaterExclusionVolumeComponent>(excl).halfExtents = {3.0f, 3.0f, 3.0f};
    Entity dryCrate = scene.CreateEntity("DryCrate");
    scene.Registry().get<TransformComponent>(dryCrate).position = {10.0f, -1.0f, 10.0f};
    scene.Registry().emplace<RigidBodyComponent>(dryCrate).mass = 50.0f;
    scene.Registry().emplace<BoxColliderComponent>(dryCrate).halfExtents = {0.5f, 0.5f, 0.5f};
    scene.Registry().emplace<BuoyancyComponent>(dryCrate);

    phys.OnPlayBegin(scene);
    waterSys.OnPlayBegin(scene);

    waterSys.FixedUpdate(scene, 1.0 / 60.0);
    phys.FixedUpdate(scene, 1.0 / 60.0);

    // Air crate: NOT submerged, 0 force
    const auto& airBuoy = scene.Registry().get<BuoyancyComponent>(airCrate);
    REQUIRE(!airBuoy.isSubmerged);
    REQUIRE(airBuoy.lastBuoyancyForce.y == Catch::Approx(0.0f));

    // Water crate: submerged, positive Archimedes upward force
    const auto& waterBuoy = scene.Registry().get<BuoyancyComponent>(waterCrate);
    REQUIRE(waterBuoy.isSubmerged);
    REQUIRE(waterBuoy.lastBuoyancyForce.y > 0.0f);
    REQUIRE(waterBuoy.lastBuoyancyForce.y <= waterBuoy.maxBuoyancyForce);

    // Dry crate inside exclusion volume: NOT submerged, 0 force
    const auto& dryBuoy = scene.Registry().get<BuoyancyComponent>(dryCrate);
    REQUIRE(!dryBuoy.isSubmerged);
    REQUIRE(dryBuoy.lastBuoyancyForce.y == Catch::Approx(0.0f));

    waterSys.OnPlayEnd(scene);
    phys.OnPlayEnd(scene);
}

TEST_CASE("XGraph binds and executes all 11 Water bodies and buoyancy nodes", "[waterscape][xgraph]") {
    const auto& reg = XGraph::NodeRegistry::Default();
    const char* waterNodeIds[] = {
        "xg.water_bodies_and_buoyancy.find_water_body",
        "xg.water_bodies_and_buoyancy.sample_water_height",
        "xg.water_bodies_and_buoyancy.sample_water_normal",
        "xg.water_bodies_and_buoyancy.sample_water_flow",
        "xg.water_bodies_and_buoyancy.is_underwater",
        "xg.water_bodies_and_buoyancy.set_water_level",
        "xg.water_bodies_and_buoyancy.set_water_flow_speed",
        "xg.water_bodies_and_buoyancy.set_wave_intensity",
        "xg.water_bodies_and_buoyancy.add_water_disturbance",
        "xg.water_bodies_and_buoyancy.apply_buoyancy",
        "xg.water_bodies_and_buoyancy.set_underwater_post_process",
    };

    for (const char* id : waterNodeIds) {
        const auto* def = reg.FindNodeDefinition(id);
        REQUIRE(def != nullptr);
        REQUIRE(def->availability == XGraph::ImplementationStatus::RuntimeBound);
        REQUIRE(def->missingDependencies.empty());
        REQUIRE(reg.FindRuntimeBinding(id) != nullptr);
    }

    Scene scene;
    PhysicsSceneSystem phys;
    WaterscapeSystem waterSys;
    Entity lake = SpawnWaterBodyLake(scene, "Lake", {0.0f, 0.0f, 0.0f});
    Entity boat = scene.CreateEntity("Boat");
    scene.Registry().get<TransformComponent>(boat).position = {0.0f, -0.5f, 0.0f};
    scene.Registry().emplace<RigidBodyComponent>(boat).mass = 100.0f;
    scene.Registry().emplace<BoxColliderComponent>(boat).halfExtents = {1.0f, 0.5f, 2.0f};

    phys.OnPlayBegin(scene);
    waterSys.OnPlayBegin(scene);
    API::ApiContext api(scene, API::Environment::PlayInEditor);

    XGraph::Graph g(1, "WaterGraph");
    auto* setLevel = g.AddNode(reg, "xg.water_bodies_and_buoyancy.set_water_level");
    auto* applyBuoy = g.AddNode(reg, "xg.water_bodies_and_buoyancy.apply_buoyancy");
    setLevel->FindPinByName("Level", XGraph::PinDirection::Input)->defaultValue = SerialValue(2.0);
    REQUIRE(g.ConnectByNodePin(setLevel->nodeId, "Then", applyBuoy->nodeId, "In"));

    XGraph::GraphRuntimeState state;
    XGraph::ExecutionContext ctx(g, state, &api);
    ctx.SetOwnerEntity(API::EntityHandle{api.GetSceneHandle().id, static_cast<u32>(lake)});
    REQUIRE(ctx.ExecuteFromNode(setLevel->nodeId));
    REQUIRE(scene.Registry().get<WaterBodyComponent>(lake).waterLevel == Catch::Approx(2.0f));

    // Apply buoyancy to boat
    ctx.SetOwnerEntity(API::EntityHandle{api.GetSceneHandle().id, static_cast<u32>(boat)});
    REQUIRE(ctx.ExecuteFromNode(applyBuoy->nodeId));
    REQUIRE(state.lastOutputs[std::to_string(applyBuoy->nodeId) + ":Applied"].AsBool());

    waterSys.OnPlayEnd(scene);
    phys.OnPlayEnd(scene);
}

TEST_CASE("All Waterscape components simulate together in Play mode", "[waterscape][simulation]") {
    Scene scene;
    PhysicsSceneSystem phys;
    WaterscapeSystem waterSys;

    // 1. Lake with WaterSurfaceComponent (Gerstner disabled so ripples are isolated) & WaterFlowComponent
    Entity lake = SpawnWaterBodyLake(scene, "Lake", {0.0f, 0.0f, 0.0f});
    auto& lakeWb = scene.Registry().get<WaterBodyComponent>(lake);
    lakeWb.waterLevel = 0.0f;
    lakeWb.waveAmplitude = 0.5f;
    auto& surf = scene.Registry().get_or_emplace<WaterSurfaceComponent>(lake);
    surf.enableGerstnerWaves = false;
    auto& flow = scene.Registry().get_or_emplace<WaterFlowComponent>(lake);
    flow.flowDirection = {1.0f, 0.0f};
    flow.flowSpeed = 2.0f;
    flow.turbulence = 0.5f;

    // 2. River with WaterSplineComponent extending beyond boundsHalfExtents
    Entity river = scene.CreateEntity("SplineRiver");
    auto& rWb = scene.Registry().emplace<WaterBodyComponent>(river);
    rWb.kind = WaterBodyKind::River;
    rWb.boundsHalfExtents = {1.0f, 2.0f, 1.0f};  // intentionally tiny AABB
    auto& spline = scene.Registry().emplace<WaterSplineComponent>(river);
    spline.controlPoints = {{200.0f, 0.0f, 0.0f}, {200.0f, 0.0f, 80.0f}};
    spline.riverWidth = 10.0f;
    spline.flowSpeed = 3.0f;

    // 3. Moving WaterInteractionComponent entity near lake surface
    Entity wakeMaker = scene.CreateEntity("WakeMaker");
    scene.Registry().get<TransformComponent>(wakeMaker).position = {0.0f, 0.0f, 0.0f};
    auto& inter = scene.Registry().emplace<WaterInteractionComponent>(wakeMaker);
    inter.enabled = true;
    inter.wakeStrength = 4.0f;
    inter.rippleRadius = 2.5f;
    inter.minVelocityThreshold = 0.2f;

    // 4. Swimmer with SwimmingComponent + RigidBodyComponent (no BuoyancyComponent)
    Entity swimmer = scene.CreateEntity("Swimmer");
    scene.Registry().get<TransformComponent>(swimmer).position = {10.0f, -1.5f, 10.0f};
    auto& swRb = scene.Registry().emplace<RigidBodyComponent>(swimmer);
    swRb.mass = 75.0f;
    auto& swComp = scene.Registry().emplace<SwimmingComponent>(swimmer);
    swComp.neutralBuoyancyDepth = 0.8f;

    phys.OnPlayBegin(scene);
    waterSys.OnPlayBegin(scene);

    // Verify WaterSurfaceComponent(enableGerstnerWaves=false) produces flat height before wakes
    REQUIRE(WaterscapeSystem::SampleWaterHeight(scene, lake, {0.0f, 0.0f, 0.0f}, 1.0) == Catch::Approx(0.0f));

    // Verify WaterSplineComponent finds river outside tiny AABB and flows along +Z
    REQUIRE(WaterscapeSystem::FindWaterBody(scene, {202.0f, 0.0f, 50.0f}) == river);
    const Math::Vec3 riverFlow = WaterscapeSystem::SampleWaterFlow(scene, river, {202.0f, 0.0f, 50.0f}, 0.0f, 0.0);
    REQUIRE(riverFlow.z > 2.5f);

    // Verify WaterFlowComponent turbulence perturbs flow
    const Math::Vec3 lakeFlowA = WaterscapeSystem::SampleWaterFlow(scene, lake, {1.0f, 0.0f, 2.0f}, 0.0f, 0.5);
    const Math::Vec3 lakeFlowB = WaterscapeSystem::SampleWaterFlow(scene, lake, {6.0f, 0.0f, 7.0f}, 0.0f, 1.5);
    REQUIRE((std::abs(lakeFlowA.x - lakeFlowB.x) > 1e-3f || std::abs(lakeFlowA.z - lakeFlowB.z) > 1e-3f));

    // Step simulation while moving wakeMaker across the lake surface
    for (int i = 0; i < 15; ++i) {
        scene.Registry().get<TransformComponent>(wakeMaker).position.x += 0.25f;
        waterSys.FixedUpdate(scene, 1.0 / 60.0);
        phys.FixedUpdate(scene, 1.0 / 60.0);
    }

    // Wake should disturb water height/normal near wakeMaker
    const Math::Vec3 wakePos = scene.Registry().get<TransformComponent>(wakeMaker).position;
    const f32 hNearWake = WaterscapeSystem::SampleWaterHeight(scene, lake, {wakePos.x - 0.5f, 0.0f, wakePos.z}, 0.25);
    const Math::Vec3 nNearWake = WaterscapeSystem::SampleWaterNormal(scene, lake, {wakePos.x - 0.5f, 0.0f, wakePos.z}, 0.25);
    REQUIRE(std::abs(hNearWake) > 1e-5f);
    REQUIRE(nNearWake.y < 1.0f);

    // Swimmer should be detected as swimming and held near neutralBuoyancyDepth rather than plummeting
    REQUIRE(swComp.isSwimming);
    REQUIRE(swComp.submersionDepth > 0.0f);
    REQUIRE(scene.Registry().get<TransformComponent>(swimmer).position.y > -2.0f);

    // 5. Heavy rigid body (2000 kg) with useObjectMass=true dropped into raised water body (y=5.0)
    Entity highPool = SpawnWaterBodyLake(scene, "HighPool", {100.0f, 5.0f, 100.0f});
    auto& hpWb = scene.Registry().get<WaterBodyComponent>(highPool);
    hpWb.boundsHalfExtents = {20.0f, 10.0f, 20.0f};
    hpWb.waveAmplitude = 0.0f;

    Entity heavyCrate = scene.CreateEntity("HeavyCrate");
    scene.Registry().get<TransformComponent>(heavyCrate).position = {100.0f, 6.0f, 100.0f};
    scene.Registry().emplace<RigidBodyComponent>(heavyCrate).mass = 2000.0f;
    scene.Registry().emplace<BoxColliderComponent>(heavyCrate).halfExtents = {0.5f, 0.5f, 0.5f};
    auto& heavyBuoy = scene.Registry().emplace<BuoyancyComponent>(heavyCrate);
    heavyBuoy.useObjectMass = true;
    heavyBuoy.waveFollowing = false;

    // Re-begin play so PhysicsSceneSystem registers heavyCrate
    waterSys.OnPlayEnd(scene);
    phys.OnPlayEnd(scene);
    phys.OnPlayBegin(scene);
    waterSys.OnPlayBegin(scene);

    for (int i = 0; i < 120; ++i) {
        waterSys.FixedUpdate(scene, 1.0 / 60.0);
        phys.FixedUpdate(scene, 1.0 / 60.0);
    }

    const f32 heavyY = scene.Registry().get<TransformComponent>(heavyCrate).position.y;
    REQUIRE(heavyBuoy.isSubmerged);
    REQUIRE(heavyY > 3.5f);
    REQUIRE(heavyY < 6.5f);

    waterSys.OnPlayEnd(scene);
    phys.OnPlayEnd(scene);
}

TEST_CASE("Waterscape underwater camera submersion, hysteresis, and exclusion", "[waterscape][underwater]") {
    Scene scene;
    Entity lake = SpawnWaterBodyLake(scene, "Lake", {0.0f, 0.0f, 0.0f});
    auto& wb = scene.Registry().get<WaterBodyComponent>(lake);
    wb.waterLevel = 0.0f;
    wb.waterDepth = 12.0f;
    wb.waveAmplitude = 0.0f;  // flat surface at y = 0 for exact hysteresis assertions
    wb.waveIntensity = 0.0f;

    auto& uw = scene.Registry().get_or_emplace<UnderwaterEffectsComponent>(lake);
    uw.enabled = true;
    uw.transitionHysteresis = 0.05f;
    uw.waterlineThickness = 0.04f;
    uw.blendRadius = 0.0f;
    uw.fogStartDistance = 2.0f;
    uw.fogEndDistance = 7.0f;
    uw.blurQuality = UnderwaterBlurQuality::NineTap;

    UnderwaterCameraState state;

    // 1. Well above water: inactive
    REQUIRE(!WaterscapeSystem::EvaluateCameraUnderwater(scene, {0.0f, 3.0f, 0.0f}, 0.0, false, state));
    REQUIRE(!state.active);
    REQUIRE(!state.submerged);
    REQUIRE(state.weight == Catch::Approx(0.0f));

    // 2. Well below water: active, fully submerged
    REQUIRE(WaterscapeSystem::EvaluateCameraUnderwater(scene, {0.0f, -2.0f, 0.0f}, 0.0, false, state));
    REQUIRE(state.active);
    REQUIRE(state.submerged);
    REQUIRE(state.weight == Catch::Approx(1.0f));
    REQUIRE(state.settings.fogStartDistance == Catch::Approx(2.0f));
    REQUIRE(state.settings.fogEndDistance == Catch::Approx(7.0f));
    REQUIRE(state.settings.blurQuality == UnderwaterBlurQuality::NineTap);

    // 3. Hysteresis: at y = -0.02 (above -hysteresis = -0.05), stays NOT submerged if prev=false,
    //    but stays submerged if prev=true.
    REQUIRE(WaterscapeSystem::EvaluateCameraUnderwater(scene, {0.0f, -0.02f, 0.0f}, 0.0, false, state));
    REQUIRE(!state.submerged);
    REQUIRE(state.active);  // within waterline band (0.04)

    REQUIRE(WaterscapeSystem::EvaluateCameraUnderwater(scene, {0.0f, -0.02f, 0.0f}, 0.0, true, state));
    REQUIRE(state.submerged);
    REQUIRE(state.active);

    // 4. Exclusion volume suppresses underwater rendering
    Entity excl = SpawnWaterExclusionVolume(scene, "DryRoom", {0.0f, -2.0f, 0.0f});
    scene.Registry().get<WaterExclusionVolumeComponent>(excl).halfExtents = {2.0f, 2.0f, 2.0f};
    REQUIRE(!WaterscapeSystem::EvaluateCameraUnderwater(scene, {0.0f, -2.0f, 0.0f}, 0.0, true, state));
    REQUIRE(!state.active);

    // 5. Disabling UnderwaterEffectsComponent suppresses underwater rendering
    scene.Registry().get<WaterExclusionVolumeComponent>(excl).active = false;
    uw.enabled = false;
    REQUIRE(!WaterscapeSystem::EvaluateCameraUnderwater(scene, {0.0f, -2.0f, 0.0f}, 0.0, false, state));
    REQUIRE(!state.active);
}
