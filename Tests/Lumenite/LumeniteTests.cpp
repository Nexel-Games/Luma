#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "Luma/API/Context.h"
#include "Luma/Lumenite/Actors/LumeniteActors.h"
#include "Luma/Lumenite/Components/LumeniteComponents.h"
#include "Luma/Lumenite/Components/LumeniteReflection.h"
#include "Luma/Lumenite/System/LumeniteSystem.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"

using namespace Luma;
using namespace Luma::Lumenite;

namespace {

Entity SpawnBox(Scene& scene, const char* name, Math::Vec3 pos, Math::Vec3 scale,
                Math::Vec3 albedo, Math::Vec3 emissive = {0.0f, 0.0f, 0.0f}) {
    Entity e = scene.CreateEntity(name);
    auto& tr = scene.Registry().get<TransformComponent>(e);
    tr.position = pos;
    tr.scale = scale;
    scene.Registry().emplace<MeshRendererComponent>(e);
    LumeniteSystem::SetSurfaceAppearance(scene, e, {albedo, emissive, {0.5f, 0.5f, 0.5f}, true});
    return e;
}

}  // namespace

TEST_CASE("Lumenite components register and reflect cleanly", "[lumenite]") {
    ComponentRegistry reg;
    auto tokens = RegisterLumeniteComponents(reg);
    REQUIRE(reg.Find("LumeniteVolume") != nullptr);
    REQUIRE(reg.Find("LumeniteProbeVolume") != nullptr);
    REQUIRE(reg.Find("LumeniteSettings") != nullptr);
    REQUIRE(reg.Find("LumeniteSceneCapture") != nullptr);
    REQUIRE(reg.Find("LumeniteExclusionVolume") != nullptr);
}

TEST_CASE("Lumenite enclosed room GI: indirect bounce, color bleeding, emissive, dynamic updates", "[lumenite][gi]") {
    Scene scene;
    LumeniteSystem sys;

    // Enclosed Cornell-style room: [-6, +6] X, [0, 6] Y, [-6, +6] Z
    SpawnBox(scene, "Floor", {0.0f, -0.5f, 0.0f}, {12.0f, 1.0f, 12.0f}, {0.8f, 0.8f, 0.8f});
    SpawnBox(scene, "Ceiling", {0.0f, 6.5f, 0.0f}, {12.0f, 1.0f, 12.0f}, {0.8f, 0.8f, 0.8f});
    SpawnBox(scene, "BackWall", {0.0f, 3.0f, -6.5f}, {12.0f, 6.0f, 1.0f}, {0.8f, 0.8f, 0.8f});
    SpawnBox(scene, "FrontWall", {0.0f, 3.0f, 6.5f}, {12.0f, 6.0f, 1.0f}, {0.8f, 0.8f, 0.8f});
    SpawnBox(scene, "RedLeftWall", {-6.5f, 3.0f, 0.0f}, {1.0f, 6.0f, 12.0f}, {0.95f, 0.05f, 0.05f});
    SpawnBox(scene, "GreenRightWall", {6.5f, 3.0f, 0.0f}, {1.0f, 6.0f, 12.0f}, {0.05f, 0.95f, 0.05f});

    // Interior divider creating a shadowed alcove at Z = -4.5 (blocked from direct light at Z = +2)
    Entity divider = SpawnBox(scene, "Divider", {0.0f, 2.0f, -2.5f}, {8.0f, 4.0f, 0.6f}, {0.8f, 0.8f, 0.8f});

    Entity giVol = SpawnLumeniteVolume(scene, "LumeniteVolume", {0.0f, 3.0f, 0.0f});
    auto& settings = scene.Registry().get<LumeniteSettingsComponent>(giVol);
    settings.updateBudget = 1024;
    settings.temporalAccumulation = false;

    Entity probeVol = SpawnLumeniteProbeVolume(scene, "LumeniteProbeVolume", {0.0f, 3.0f, 0.0f});
    auto& pv = scene.Registry().get<LumeniteProbeVolumeComponent>(probeVol);
    pv.halfExtents = {6.0f, 3.0f, 6.0f};
    pv.probeSpacing = 2.0f;

    // Bright white point light in the main chamber
    Entity lightEnt = scene.CreateEntity("MainLight");
    scene.Registry().get<TransformComponent>(lightEnt).position = {0.0f, 4.0f, 2.0f};
    auto& lc = scene.Registry().emplace<LightComponent>(lightEnt);
    lc.type = LightType::Point;
    lc.color = {1.0f, 1.0f, 1.0f};
    lc.intensity = 12.0f;
    lc.attenuationRadius = 18.0f;

    sys.OnPlayBegin(scene);
    sys.FixedUpdate(scene, 1.0 / 60.0);

    // 1. Indirect light reaches shadowed alcove behind divider
    const Math::Vec3 alcoveIrr = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.0f, -4.5f}, {0.0f, 0.0f, 1.0f});
    REQUIRE((alcoveIrr.x + alcoveIrr.y + alcoveIrr.z) > 0.01f);

    // 2. Color bleeding from red left wall and green right wall
    const Math::Vec3 nearRed = LumeniteSystem::SampleIrradiance(scene, {-4.5f, 2.5f, 1.5f}, {1.0f, 0.0f, 0.0f});
    const Math::Vec3 nearGreen = LumeniteSystem::SampleIrradiance(scene, {4.5f, 2.5f, 1.5f}, {-1.0f, 0.0f, 0.0f});
    REQUIRE(nearRed.x > nearRed.y);
    REQUIRE(nearRed.x > nearRed.z);
    REQUIRE(nearGreen.y > nearGreen.x);
    REQUIRE(nearGreen.y > nearGreen.z);

    // 3. Dynamic light color change updates GI
    lc.color = {0.05f, 0.1f, 1.0f};
    lc.intensity = 18.0f;
    sys.FixedUpdate(scene, 1.0 / 60.0);
    const Math::Vec3 blueCenter = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.5f, 1.5f}, {0.0f, 1.0f, 0.0f});
    REQUIRE(blueCenter.z > blueCenter.x);

    // 4. Emissive contribution illuminates nearby probes even with direct light off
    lc.intensity = 0.0f;
    SpawnBox(scene, "EmissivePanel", {0.0f, 2.0f, -5.0f}, {2.0f, 2.0f, 0.5f},
             {0.1f, 0.1f, 0.1f}, {12.0f, 6.0f, 1.0f});
    LumeniteSystem::InvalidateAll(scene);
    sys.FixedUpdate(scene, 1.0 / 60.0);
    const Math::Vec3 nearEmissive = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.0f, -4.0f}, {0.0f, 0.0f, -1.0f});
    REQUIRE(nearEmissive.x > nearEmissive.z);
    REQUIRE(nearEmissive.x > 0.05f);

    // 5. Geometry movement triggers automatic region invalidation & update
    lc.intensity = 12.0f;
    lc.color = {1.0f, 1.0f, 1.0f};
    sys.FixedUpdate(scene, 1.0 / 60.0);
    const Math::Vec3 beforeMove = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.0f, -4.5f});
    scene.Registry().get<TransformComponent>(divider).position.x = 12.0f;  // open the divider
    sys.FixedUpdate(scene, 1.0 / 60.0);
    const Math::Vec3 afterMove = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.0f, -4.5f});
    REQUIRE(std::abs(afterMove.x - beforeMove.x) > 1e-4f);

    // 6. Temporal accumulation stability & exclusion volume suppression
    settings.temporalAccumulation = true;
    sys.FixedUpdate(scene, 1.0 / 60.0);
    const Math::Vec3 stableA = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.5f, 1.5f});
    sys.FixedUpdate(scene, 1.0 / 60.0);
    const Math::Vec3 stableB = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.5f, 1.5f});
    REQUIRE(stableA.x == Catch::Approx(stableB.x).margin(0.05f));

    Entity excl = SpawnLumeniteExclusionVolume(scene, "Excl", {0.0f, 2.5f, 1.5f});
    scene.Registry().get<LumeniteExclusionVolumeComponent>(excl).halfExtents = {1.5f, 1.5f, 1.5f};
    const Math::Vec3 excludedIrr = LumeniteSystem::SampleIrradiance(scene, {0.0f, 2.5f, 1.5f});
    REQUIRE(excludedIrr.x == Catch::Approx(0.0f));
    REQUIRE(excludedIrr.y == Catch::Approx(0.0f));
    REQUIRE(excludedIrr.z == Catch::Approx(0.0f));

    // 7. Quality changes & hardware capability fallback
    LumeniteSystem::SetQuality(scene, LumeniteQuality::Low);
    REQUIRE(LumeniteSystem::ResolveSettings(scene).giResolutionScale == Catch::Approx(0.25f));
    LumeniteSystem::SetQuality(scene, LumeniteQuality::Cinematic);
    REQUIRE(LumeniteSystem::ResolveSettings(scene).giResolutionScale == Catch::Approx(1.0f));

    LumeniteSystem::SetHardwareRayTracingSupported(false, "MockSoftwareGPU");
    auto caps = LumeniteSystem::QueryCapabilities();
    REQUIRE(caps.ResolveBackend(LumeniteHardwareMode::HardwareRayTracing, true, true) ==
            LumeniteBackend::SoftwareRadianceProbes);
    REQUIRE(caps.ResolveBackend(LumeniteHardwareMode::Auto, true, false) ==
            LumeniteBackend::ScreenSpaceGI);
    REQUIRE(caps.ResolveBackend(LumeniteHardwareMode::Auto, false, true) ==
            LumeniteBackend::Disabled);

    LumeniteSystem::SetHardwareRayTracingSupported(true, "MockRTGPU");
    REQUIRE(LumeniteSystem::QueryCapabilities().ResolveBackend(LumeniteHardwareMode::Auto, true, true) ==
            LumeniteBackend::HardwareRayTracing);
    LumeniteSystem::SetHardwareRayTracingSupported(false);

    sys.OnPlayEnd(scene);
}

TEST_CASE("XGraph binds and executes all Lighting and Lumenite GI nodes", "[lumenite][xgraph]") {
    const auto& reg = XGraph::NodeRegistry::Default();
    const char* lumeniteNodeIds[] = {
        "xg.lighting_and_lumenite_gi.set_light_intensity",
        "xg.lighting_and_lumenite_gi.set_light_color",
        "xg.lighting_and_lumenite_gi.set_light_temperature",
        "xg.lighting_and_lumenite_gi.set_light_radius",
        "xg.lighting_and_lumenite_gi.set_light_cast_shadows",
        "xg.lighting_and_lumenite_gi.set_skylight_intensity",
        "xg.lighting_and_lumenite_gi.recapture_skylight",
        "xg.lighting_and_lumenite_gi.set_exposure_compensation",
        "xg.lighting_and_lumenite_gi.set_lumenite_quality",
        "xg.lighting_and_lumenite_gi.enable_lumenite_gi",
        "xg.lighting_and_lumenite_gi.enable_lumenite_reflections",
        "xg.lighting_and_lumenite_gi.invalidate_gi_region",
        "xg.lighting_and_lumenite_gi.get_lighting_quality",
    };

    for (const char* id : lumeniteNodeIds) {
        const auto* def = reg.FindNodeDefinition(id);
        REQUIRE(def != nullptr);
        REQUIRE(def->availability == XGraph::ImplementationStatus::RuntimeBound);
        REQUIRE(def->missingDependencies.empty());
        REQUIRE(reg.FindRuntimeBinding(id) != nullptr);
    }

    Scene scene;
    Entity light = scene.CreateEntity("TestLight");
    scene.Registry().emplace<LightComponent>(light);
    Entity env = scene.CreateEntity("TestEnv");
    scene.Registry().emplace<EnvironmentComponent>(env);
    Entity pp = scene.CreateEntity("TestPP");
    scene.Registry().emplace<PostProcessComponent>(pp);

    API::ApiContext api(scene, API::Environment::PlayInEditor);
    XGraph::Graph g(1, "LumeniteGraph");
    auto* setQuality = g.AddNode(reg, "xg.lighting_and_lumenite_gi.set_lumenite_quality");
    auto* enableGi = g.AddNode(reg, "xg.lighting_and_lumenite_gi.enable_lumenite_gi");
    auto* setLight = g.AddNode(reg, "xg.lighting_and_lumenite_gi.set_light_intensity");
    setQuality->FindPinByName("Tier", XGraph::PinDirection::Input)->defaultValue = SerialValue("Epic");
    enableGi->FindPinByName("Enabled", XGraph::PinDirection::Input)->defaultValue = SerialValue(true);
    setLight->FindPinByName("Value", XGraph::PinDirection::Input)->defaultValue = SerialValue(9.5);
    REQUIRE(g.ConnectByNodePin(setQuality->nodeId, "Then", enableGi->nodeId, "In"));
    REQUIRE(g.ConnectByNodePin(enableGi->nodeId, "Then", setLight->nodeId, "In"));

    XGraph::GraphRuntimeState state;
    XGraph::ExecutionContext ctx(g, state, &api);
    ctx.SetOwnerEntity(API::EntityHandle{api.GetSceneHandle().id, static_cast<u32>(light)});
    REQUIRE(ctx.ExecuteFromNode(setQuality->nodeId));
    REQUIRE(LumeniteSystem::GetQuality(scene) == LumeniteQuality::Epic);
    REQUIRE(LumeniteSystem::IsGIEnabled(scene));
    REQUIRE(scene.Registry().get<LightComponent>(light).intensity == Catch::Approx(9.5f));
}
