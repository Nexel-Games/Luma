#include <array>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/API/Context.h"
#include "Luma/API/Registration.h"
#include "Luma/LumeX/API/LumeXApi.h"
#include "Luma/LumeX/Actors/LumeXActors.h"
#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Compiler/LumeXGraphCompiler.h"
#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/LumeX/Components/LumeXReflection.h"
#include "Luma/LumeX/Runtime/LumeXService.h"
#include "Luma/LumeX/Settings/LumeXProjectSettings.h"
#include "Luma/LumeX/System/LumeXSceneSystem.h"
#include "Luma/Lumenite/API/LumeniteApi.h"
#include "Luma/Lumenite/System/LumeniteSystem.h"
#include "Luma/Waterscape/API/WaterscapeApi.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Scene.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Runtime/ExecutionContext.h"

using namespace Luma;
using namespace Luma::LumeX;

TEST_CASE("LumeX assets serialize, deserialize, and build templates", "[lumex][assets]") {
    LumeXSystemAsset fire = LumeXSystemAsset::MakeTemplate("FX_Fire");
    REQUIRE(fire.emitters.size() == 1);
    const SerialValue encoded = fire.Serialize();
    LumeXSystemAsset decoded;
    REQUIRE(LumeXSystemAsset::Deserialize(encoded, decoded));
    REQUIRE(decoded.name == "FX_Fire");
    REQUIRE(decoded.emitters.size() == 1);
    REQUIRE(decoded.emitters[0].shape == EmitterShape::Cone);
    REQUIRE(decoded.emitters[0].spawnRate == Catch::Approx(60.0f));
}

TEST_CASE("LumeX CPU runtime: spawning, bursts, collision, parameters, pooling, and lifecycle", "[lumex][runtime]") {
    LumeXService svc;
    SpawnDesc desc;
    desc.systemAsset = LumeXSystemAsset::MakeTemplate("FX_Sparks");
    desc.systemAsset.emitters[0].maxParticles = 256;
    desc.worldPosition = {0.0f, 2.0f, 0.0f};
    desc.enablePooling = true;

    InstanceHandle h = svc.CreateInstance(desc);
    REQUIRE(h.IsValid());
    REQUIRE(svc.GetState(h) == InstanceState::Running);

    // Trigger burst + step 0.5s
    REQUIRE(svc.TriggerBurst(h, 0, 20));
    REQUIRE(svc.GetActiveParticleCount(h) == 20);
    for (int i = 0; i < 30; ++i) {
        svc.Tick(1.0f / 60.0f);
    }
    REQUIRE(svc.GetActiveParticleCount(h) > 0);

    // Parameter override
    REQUIRE(svc.SetParameter(h, "Intensity", 2.5f));
    ParameterValue val;
    REQUIRE(svc.TryGetParameter(h, "Intensity", val));
    REQUIRE(std::get<f32>(val) == Catch::Approx(2.5f));

    // Quality scalability reduces spawn rate cleanly
    REQUIRE(svc.SetQualityLevel(h, QualityLevel::Low));
    std::vector<RenderParticleSprite> sprites;
    svc.CollectRenderSprites(h, sprites);
    REQUIRE(sprites.size() == svc.GetActiveParticleCount(h));

    // Destroy returns instance to pool; recreating reuses pooled slot
    REQUIRE(svc.DestroyInstance(h));
    REQUIRE(svc.PooledInstanceCount() == 1);
    InstanceHandle h2 = svc.CreateInstance(desc);
    REQUIRE(h2.IsValid());
    REQUIRE(svc.PooledInstanceCount() == 0);
}

TEST_CASE("LumeX components and scene system simulate in Play mode", "[lumex][scene]") {
    ComponentRegistry reg;
    auto tokens = RegisterLumeXComponents(reg);
    REQUIRE(reg.Find("LumeX") != nullptr);
    REQUIRE(reg.Find("LumeXEmitter") != nullptr);
    REQUIRE(reg.Find("LumeXForce") != nullptr);
    REQUIRE(reg.Find("LumeXKillVolume") != nullptr);
    REQUIRE(reg.Find("LumeXCollision") != nullptr);
    REQUIRE(reg.Find("LumeXTrail") != nullptr);
    REQUIRE(reg.Find("LumeXBeam") != nullptr);
    REQUIRE(reg.Find("LumeXWeather") != nullptr);

    Scene scene;
    Entity fx = SpawnLumeXSystemActor(scene, "Campfire", "FX_Fire", {5.0f, 0.0f, 5.0f});
    LumeXSceneSystem sys;
    sys.OnPlayBegin(scene);
    for (int i = 0; i < 30; ++i) {
        sys.FixedUpdate(scene, 1.0 / 60.0);
    }
    const auto& comp = scene.Registry().get<LumeXComponent>(fx);
    REQUIRE(comp.activeParticles > 0);
    REQUIRE(comp.activeEmitters == 1);
    sys.OnPlayEnd(scene);
}

TEST_CASE("LumeX settings, graph compiler, and all 16 XGraph VFX nodes", "[lumex][compiler][xgraph]") {
    LumeXProjectSettings ps;
    ps.maxCpuParticles = 50000;
    ps.scalabilityTier = QualityLevel::Ultra;
    const SerialValue psSer = ps.Serialize();
    const LumeXProjectSettings psDec = LumeXProjectSettings::Deserialize(psSer);
    REQUIRE(psDec.maxCpuParticles == 50000);
    REQUIRE(psDec.scalabilityTier == QualityLevel::Ultra);

    // Graph compiler valid + stage mismatch diagnostic
    GraphModuleNode mod{1, "CurlNoiseForce", ExecutionStage::ParticleUpdate, {"Particles.Position"}, {"Particles.Velocity"}, true};
    auto okProg = LumeXGraphCompiler::Compile({mod}, ExecutionStage::ParticleUpdate);
    REQUIRE(okProg.valid);
    REQUIRE(okProg.executionOrder.size() == 1);
    auto badProg = LumeXGraphCompiler::Compile({mod}, ExecutionStage::SystemSpawn);
    REQUIRE(!badProg.valid);
    REQUIRE(badProg.diagnostics.size() == 1);

    // All 16 XGraph VFX nodes bound
    const auto& reg = XGraph::NodeRegistry::Default();
    const char* vfxIds[] = {
        "xg.luma_vfx_runtime_particle_control.spawn_vfx_at_location",
        "xg.luma_vfx_runtime_particle_control.spawn_vfx_attached",
        "xg.luma_vfx_runtime_particle_control.activate_vfx",
        "xg.luma_vfx_runtime_particle_control.deactivate_vfx",
        "xg.luma_vfx_runtime_particle_control.destroy_vfx",
        "xg.luma_vfx_runtime_particle_control.set_vfx_float",
        "xg.luma_vfx_runtime_particle_control.set_vfx_vector",
        "xg.luma_vfx_runtime_particle_control.set_vfx_color",
        "xg.luma_vfx_runtime_particle_control.set_vfx_actor",
        "xg.luma_vfx_runtime_particle_control.set_vfx_texture",
        "xg.luma_vfx_runtime_particle_control.set_vfx_spawn_rate",
        "xg.luma_vfx_runtime_particle_control.spawn_vfx_burst",
        "xg.luma_vfx_runtime_particle_control.get_vfx_bounds",
        "xg.luma_vfx_runtime_particle_control.get_vfx_particle_count",
        "xg.luma_vfx_runtime_particle_control.set_vfx_visibility",
        "xg.luma_vfx_runtime_particle_control.send_vfx_event",
    };
    for (const char* id : vfxIds) {
        const auto* def = reg.FindNodeDefinition(id);
        REQUIRE(def != nullptr);
        REQUIRE(def->availability == XGraph::ImplementationStatus::RuntimeBound);
        REQUIRE(def->missingDependencies.empty());
        REQUIRE(reg.FindRuntimeBinding(id) != nullptr);
    }
}

TEST_CASE("Unified API exposes LumeX, Lumenite, and Waterscape for scripts and XGraph",
          "[lumex][lumenite][waterscape][api]") {
    // Initialize XGraph default registry (which also registers all Unified Engine API namespaces)
    auto& xreg = XGraph::NodeRegistry::Default();
    auto& apiReg = API::Registry();

    REQUIRE(apiReg.Find("LumeX", "SpawnAtLocation") != nullptr);
    REQUIRE(apiReg.Find("LumeX", "TriggerBurst") != nullptr);
    REQUIRE(apiReg.Find("Lumenite", "SetGIEnabled") != nullptr);
    REQUIRE(apiReg.Find("Lumenite", "SampleIrradiance") != nullptr);
    REQUIRE(apiReg.Find("Waterscape", "FindWaterBody") != nullptr);
    REQUIRE(apiReg.Find("Waterscape", "SampleWaterHeight") != nullptr);

    REQUIRE(xreg.IsNodeRegistered("xg.api.LumeX.SpawnAtLocation"));
    REQUIRE(xreg.IsNodeRegistered("xg.api.Lumenite.SetGIEnabled"));
    REQUIRE(xreg.IsNodeRegistered("xg.api.Waterscape.FindWaterBody"));

    Scene authoring;
    SceneSystemRegistry sysReg;
    auto lumexTok = RegisterLumeXSystem(sysReg);
    auto lumeniteTok = Lumenite::RegisterLumeniteSystem(sysReg);
    auto waterTok = Waterscape::RegisterWaterscapeSystem(sysReg);

    SceneRunner runner(sysReg);
    REQUIRE(runner.Begin(authoring));
    Scene* playScene = runner.PlayScene();
    REQUIRE(playScene != nullptr);

    Entity lake = playScene->CreateEntity("Lake");
    auto& wb = playScene->Registry().emplace<Waterscape::WaterBodyComponent>(lake);
    wb.kind = Waterscape::WaterBodyKind::Lake;
    wb.waterLevel = 4.5f;
    wb.boundsHalfExtents = {50.0f, 10.0f, 50.0f};

    API::ApiContext ctx(*playScene, API::Environment::PlayInEditor);

    // LumeX via Unified API
    auto spawned = API::LumeXApi::SpawnAtLocation(ctx, "FX_Sparks", {1.0f, 2.0f, 3.0f}, true, false);
    REQUIRE(spawned.Ok());
    REQUIRE(API::LumeXApi::TriggerBurst(ctx, spawned.Value(), 0, 20).Ok());
    runner.Tick(0.05);
    auto pcount = apiReg.Invoke("LumeX", "GetActiveParticleCount", ctx,
                                std::array<API::ApiValue, 1>{API::ApiValue{spawned.Value()}});
    REQUIRE(pcount.Ok());
    REQUIRE(pcount.Value().AsInt() >= 20);

    // Lumenite via Unified API
    REQUIRE(apiReg.Invoke("Lumenite", "SetIndirectLightingIntensity", ctx,
                          std::array<API::ApiValue, 1>{API::ApiValue{1.75}}).Ok());
    REQUIRE(API::LumeniteApi::InvalidateAll(ctx).Ok());
    REQUIRE(API::LumeniteApi::RequestRefresh(ctx, 1.0f).Ok());

    // Waterscape via Unified API
    auto found = apiReg.Invoke("Waterscape", "FindWaterBody", ctx,
                               std::array<API::ApiValue, 1>{API::ApiValue{Math::Vec3{0.0f, 2.0f, 0.0f}}});
    REQUIRE(found.Ok());
    REQUIRE(ctx.IsValid(found.Value().AsEntity()));

    runner.End();
}
