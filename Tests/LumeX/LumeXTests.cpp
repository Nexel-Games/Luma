#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>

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
#include "Luma/LumeX/Runtime/LumeXRenderGeometry.h"
#include "Luma/LumeX/Settings/LumeXProjectSettings.h"
#include "Luma/LumeX/System/LumeXSceneSystem.h"
#include "Luma/Lumenite/API/LumeniteApi.h"
#include "Luma/Lumenite/System/LumeniteSystem.h"
#include "Luma/Waterscape/API/WaterscapeApi.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Serialization/Json.h"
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

TEST_CASE("LumeX render handoff preserves each emitter's renderer and motion", "[lumex][runtime]") {
    LumeXService svc;
    SpawnDesc desc;
    desc.systemAsset.emitters.resize(2);
    desc.systemAsset.emitters[0].renderer = RendererKind::Sprite;
    desc.systemAsset.emitters[1].renderer = RendererKind::Mesh;
    desc.systemAsset.emitters[0].spawnRate = 0.0f;
    desc.systemAsset.emitters[1].spawnRate = 0.0f;
    const auto handle = svc.CreateInstance(desc);
    REQUIRE(handle.IsValid());
    REQUIRE(svc.TriggerBurst(handle, 0, 1));
    REQUIRE(svc.TriggerBurst(handle, 1, 1));
    std::vector<RenderParticleSprite> particles;
    svc.CollectRenderSprites(handle, particles);
    REQUIRE(particles.size() == 2);
    REQUIRE(particles[0].renderer == RendererKind::Sprite);
    REQUIRE(particles[0].emitterIndex == 0);
    REQUIRE(particles[1].renderer == RendererKind::Mesh);
    REQUIRE(particles[1].emitterIndex == 1);
}

TEST_CASE("LumeX strip renderers build distinct live geometry", "[lumex][render]") {
    std::vector<RenderParticleSprite> particles(4);
    particles[0].renderer = RendererKind::Ribbon;
    particles[0].position = {0.0f, 0.0f, 0.0f};
    particles[0].normalizedAge = 0.8f;
    particles[1].renderer = RendererKind::Ribbon;
    particles[1].position = {1.0f, 0.0f, 0.0f};
    particles[1].normalizedAge = 0.2f;
    particles[2].renderer = RendererKind::Trail;
    particles[2].previousPosition = {0.0f, 1.0f, 0.0f};
    particles[2].position = {0.0f, 2.0f, 0.0f};
    particles[3].renderer = RendererKind::Beam;
    particles[3].emitterOrigin = {0.0f, 0.0f, 1.0f};
    particles[3].position = {0.0f, 2.0f, 1.0f};
    std::vector<RenderParticleSegment> segments;
    BuildRenderSegments(particles, segments);
    REQUIRE(segments.size() == 3);
    REQUIRE(segments[0].start.y == Catch::Approx(1.0f));
    REQUIRE(segments[1].start.z == Catch::Approx(1.0f));
    REQUIRE(segments[2].start.x == Catch::Approx(0.0f));
    REQUIRE(segments[2].end.x == Catch::Approx(1.0f));
    particles[1].emitterIndex = 1;
    segments.clear();
    BuildRenderSegments(particles, segments);
    REQUIRE(segments.size() == 2);  // ribbons from separate emitters cannot join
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

TEST_CASE("LumeX runtime parameter bindings scale spawning, lifetime, forces and size",
          "[lumex][runtime][parameters]") {
    LumeXService svc;
    LumeXSystemAsset asset;
    asset.name = "ParamTest";
    LumeXEmitterAsset em;
    em.spawnRate = 100.0f;
    em.lifetimeMin = 1.0f;
    em.lifetimeMax = 1.0f;
    em.gravity = {0.0f, -10.0f, 0.0f};
    em.wind = {0.0f, 0.0f, 0.0f};
    em.spriteSizeMin = {1.0f, 1.0f};
    em.spriteSizeMax = {1.0f, 1.0f};
    asset.emitters.push_back(em);
    asset.userParameters["SpawnRateScale"] = 1.0f;
    asset.userParameters["LifetimeScale"] = 1.0f;
    asset.userParameters["GravityScale"] = 1.0f;
    asset.userParameters["DragScale"] = 1.0f;
    asset.userParameters["SizeScale"] = 1.0f;
    asset.userParameters["Wind"] = Math::Vec3{0.0f, 5.0f, 0.0f};
    asset.userParameters["ColorTint"] = Math::Vec4{1.0f, 1.0f, 1.0f, 1.0f};

    SpawnDesc desc;
    desc.systemAsset = asset;
    InstanceHandle h = svc.CreateInstance(desc);
    REQUIRE(h.IsValid());

    SECTION("spawn-rate scaling controls the emission volume") {
        svc.Tick(1.0f / 60.0f);
        const u32 baseline = svc.GetActiveParticleCount(h);
        REQUIRE(baseline > 0);

        ParameterValue v;
        REQUIRE(svc.TryGetParameter(h, "SpawnRateScale", v));
        REQUIRE(std::get<f32>(v) == Catch::Approx(1.0f));
        REQUIRE(svc.SetParameter(h, "SpawnRateScale", 0.0f));
        for (int i = 0; i < 240 && svc.GetActiveParticleCount(h) > 0; ++i)
            svc.Tick(1.0f / 60.0f);
        REQUIRE(svc.GetActiveParticleCount(h) == 0);
    }

    SECTION("lifetime scaling changes how long newly spawned particles survive") {
        // Lifetime is baked per particle at spawn, so the parameter must be
        // applied to the lifetime attribute when the particle is created.
        REQUIRE(svc.SetParameter(h, "SpawnRateScale", 0.0f));
        REQUIRE(svc.SetParameter(h, "LifetimeScale", 4.0f));
        svc.TriggerBurst(h, 0, 10);
        svc.Tick(1.0f / 60.0f);
        REQUIRE(svc.GetActiveParticleCount(h) == 10);
        // Base lifetime is 1s; at 4x these particles must still be alive at 2s.
        for (int i = 0; i < 120; ++i) svc.Tick(1.0f / 60.0f);
        REQUIRE(svc.GetActiveParticleCount(h) == 10);

        REQUIRE(svc.SetParameter(h, "LifetimeScale", 0.25f));
        for (int i = 0; i < 300 && svc.GetActiveParticleCount(h) > 0; ++i)
            svc.Tick(1.0f / 60.0f);
        // Spawn rate is zero, so once the scaled lifetimes elapse nothing is left.
        REQUIRE(svc.GetActiveParticleCount(h) == 0);
    }

    SECTION("gravity, wind, drag and size parameters reach the simulation") {
        REQUIRE(svc.SetParameter(h, "GravityScale", 0.0f));
        REQUIRE(svc.SetParameter(h, "Wind", Math::Vec3{12.0f, 0.0f, 0.0f}));
        REQUIRE(svc.SetParameter(h, "DragScale", 0.0f));
        REQUIRE(svc.SetParameter(h, "SizeScale", 3.0f));
        svc.Tick(1.0f / 60.0f);
        std::vector<RenderParticleSprite> sprites;
        svc.CollectRenderSprites(h, sprites);
        REQUIRE(sprites.size() == svc.GetActiveParticleCount(h));
        for (const auto& sp : sprites) {
            REQUIRE(sp.size.x > 2.5f);
            REQUIRE(sp.size.y > 2.5f);
        }
        REQUIRE(svc.SetParameter(h, "ColorTint", Math::Vec4{1.0f, 0.0f, 0.0f, 1.0f}));
        svc.CollectRenderSprites(h, sprites);
        REQUIRE_FALSE(sprites.empty());
    }

    REQUIRE(svc.DestroyInstance(h));
}

TEST_CASE("LumeX runtime applies per-emitter size curves, alpha curves and color gradients",
          "[lumex][runtime][curves]") {
    LumeXService svc;
    LumeXSystemAsset asset;
    asset.name = "CurveTest";

    LumeXEmitterAsset sized;
    sized.spawnRate = 0.0f;
    sized.lifetimeMin = 1.0f;
    sized.lifetimeMax = 1.0f;
    sized.spriteSizeMin = {1.0f, 1.0f};
    sized.spriteSizeMax = {1.0f, 1.0f};
    sized.sizeCurve = LumeXCurve::Linear(2.0f, 2.0f);
    asset.emitters.push_back(sized);

    LumeXEmitterAsset faded;
    faded.spawnRate = 0.0f;
    faded.lifetimeMin = 1.0f;
    faded.lifetimeMax = 1.0f;
    faded.colorStart = {1.0f, 1.0f, 1.0f, 1.0f};
    faded.colorEnd = {1.0f, 1.0f, 1.0f, 0.0f};
    faded.alphaCurve = LumeXCurve::Constant(0.5f);
    asset.emitters.push_back(faded);

    LumeXEmitterAsset tinted;
    tinted.spawnRate = 0.0f;
    tinted.lifetimeMin = 1.0f;
    tinted.lifetimeMax = 1.0f;
    tinted.colorStart = {0.0f, 0.0f, 0.0f, 1.0f};
    tinted.colorEnd = {1.0f, 1.0f, 1.0f, 1.0f};
    tinted.colorGradient = LumeXGradient::TwoColor(Math::Vec4{0.0f, 1.0f, 0.0f, 1.0f},
                                                   Math::Vec4{1.0f, 0.0f, 0.0f, 1.0f});
    asset.emitters.push_back(tinted);

    SpawnDesc desc;
    desc.systemAsset = asset;
    InstanceHandle h = svc.CreateInstance(desc);
    REQUIRE(h.IsValid());
    REQUIRE(svc.TriggerBurst(h, 0, 12));
    REQUIRE(svc.TriggerBurst(h, 1, 12));
    REQUIRE(svc.TriggerBurst(h, 2, 12));
    svc.Tick(1.0f / 60.0f);

    std::vector<RenderParticleSprite> sprites;
    svc.CollectRenderSprites(h, sprites);
    REQUIRE(sprites.size() == 36);

    usize enlarged = 0;
    usize halvedAlpha = 0;
    usize tintedGreen = 0;
    for (const auto& sp : sprites) {
        if (sp.size.x > 1.7f) ++enlarged;
        if (sp.size.y > 1.7f) ++enlarged;
        if (sp.color.w > 0.35f && sp.color.w < 0.75f) ++halvedAlpha;
        if (sp.color.y > sp.color.x + 0.15f && sp.color.y > 0.6f) ++tintedGreen;
    }
    REQUIRE(enlarged >= 12);      // size curve doubled the sprite size
    REQUIRE(halvedAlpha >= 12);   // constant 0.5 alpha curve applied
    REQUIRE(tintedGreen >= 12);   // gradient sampled at spawn overrides the start color

    REQUIRE(svc.DestroyInstance(h));
}

TEST_CASE("LumeX event system spawns secondary particles via death-event handlers",
          "[lumex][runtime][events]") {
    // Core emitter: one burst of short-lived particles that generate death
    // events. Smoke emitter: spawns only in response to Core's death events.
    LumeXSystemAsset sys;
    sys.name = "EventTest";

    LumeXEmitterAsset core;
    core.id = "Core";
    core.name = "Core";
    core.looping = false;
    core.spawnRate = 0.0f;
    core.maxParticles = 128;
    core.bursts.push_back({0.0f, 40, 1, 1.0f});
    core.shape = EmitterShape::Point;
    core.lifetimeMin = 0.08f;
    core.lifetimeMax = 0.08f;
    core.velocityMin = {0.0f, 0.0f, 0.0f};
    core.velocityMax = {0.0f, 0.0f, 0.0f};
    core.gravity = {0.0f, 0.0f, 0.0f};
    core.generateDeathEvents = true;

    LumeXEmitterAsset smoke;
    smoke.id = "Smoke";
    smoke.name = "Smoke";
    smoke.looping = false;
    smoke.spawnRate = 0.0f;  // event-spawned only
    smoke.maxParticles = 256;
    smoke.shape = EmitterShape::Point;
    smoke.lifetimeMin = 5.0f;
    smoke.lifetimeMax = 5.0f;
    smoke.gravity = {0.0f, 0.0f, 0.0f};
    smoke.eventHandlers.push_back(
        {LumeXEventType::ParticleDeath, "Core", 2, 2, 0.0f, 0.0f, 256, true});

    sys.emitters.push_back(core);
    sys.emitters.push_back(smoke);

    LumeXService svc;
    SpawnDesc desc;
    desc.systemAsset = sys;
    InstanceHandle h = svc.CreateInstance(desc);
    REQUIRE(h.IsValid());

    // No events yet: smoke is empty.
    REQUIRE(svc.GetEmitterParticleCount(h, 1) == 0);

    // Tick 1 fires the burst (40 core, none dead yet).
    svc.Tick(0.05f);
    REQUIRE(svc.GetEmitterParticleCount(h, 0) == 40);
    REQUIRE(svc.GetEmitterParticleCount(h, 1) == 0);

    // Tick 2: core particles reach end of life (0.08s), generate 40 death
    // events, each handled into 2 smoke particles.
    svc.Tick(0.05f);
    REQUIRE(svc.GetEmitterParticleCount(h, 0) == 0);
    REQUIRE(svc.GetEmitterParticleCount(h, 1) == 80);

    // No further deaths: smoke count is stable.
    for (int i = 0; i < 4; ++i) svc.Tick(0.05f);
    REQUIRE(svc.GetEmitterParticleCount(h, 0) == 0);
    REQUIRE(svc.GetEmitterParticleCount(h, 1) == 80);
}

TEST_CASE("LumeX explosion-composite template and event bindings round-trip", "[lumex][assets][events]") {
    LumeXSystemAsset expl = LumeXSystemAsset::MakeTemplate("FX_ExplosionComposite");
    REQUIRE(expl.emitters.size() == 4);
    REQUIRE(expl.emitters[0].id == "Core");
    REQUIRE(expl.emitters[0].generateDeathEvents);
    REQUIRE(expl.emitters[2].id == "Smoke");
    REQUIRE(expl.emitters[2].eventHandlers.size() == 1);
    REQUIRE(expl.emitters[2].eventHandlers[0].sourceEmitterId == "Core");

    const SerialValue encoded = expl.Serialize();
    LumeXSystemAsset decoded;
    REQUIRE(LumeXSystemAsset::Deserialize(encoded, decoded));
    REQUIRE(decoded.emitters.size() == 4);
    const auto& dsmoke = decoded.emitters[2];
    REQUIRE(dsmoke.eventHandlers.size() == 1);
    REQUIRE(dsmoke.eventHandlers[0].eventType == LumeXEventType::ParticleDeath);
    REQUIRE(dsmoke.eventHandlers[0].sourceEmitterId == "Core");
    REQUIRE(dsmoke.eventHandlers[0].spawnCountMax == 2);
    REQUIRE(dsmoke.eventHandlers[0].inheritVelocity == Catch::Approx(0.15f));

    // Backward compatibility: a template with no events decodes with
    // generation off and no handlers.
    LumeXSystemAsset fire = LumeXSystemAsset::MakeTemplate("FX_Fire");
    const SerialValue fe = fire.Serialize();
    LumeXSystemAsset fd;
    REQUIRE(LumeXSystemAsset::Deserialize(fe, fd));
    REQUIRE_FALSE(fd.emitters[0].generateDeathEvents);
    REQUIRE(fd.emitters[0].eventHandlers.empty());
}

TEST_CASE("LumeX flipbook sub-image index: life mode, fps loop, and single frame",
          "[lumex][runtime][flipbook]") {
    // Single-frame sheet never animates.
    REQUIRE(FlipbookSubImageIndex(0.5f, 1.0f, 1, 1, 0.0f) == 0.0f);
    REQUIRE(FlipbookSubImageIndex(0.5f, 1.0f, 1, 1, 30.0f) == 0.0f);

    // Life mode (fps <= 0): 16-frame sheet played once over a 2s life.
    REQUIRE(FlipbookSubImageIndex(0.0f, 2.0f, 4, 4, 0.0f) == Catch::Approx(0.0f));
    REQUIRE(FlipbookSubImageIndex(1.0f, 2.0f, 4, 4, 0.0f) == Catch::Approx(8.0f));
    // At end of life the last frame holds (never wraps back to 0).
    const f32 endIdx = FlipbookSubImageIndex(2.0f, 2.0f, 4, 4, 0.0f);
    REQUIRE(endIdx < 16.0f);
    REQUIRE(static_cast<int>(endIdx) == 15);

    // FPS loop mode: 4 frames at 10 fps. age 0.25s -> 2.5; age 0.45s wraps.
    REQUIRE(FlipbookSubImageIndex(0.25f, 100.0f, 4, 1, 10.0f) == Catch::Approx(2.5f));
    REQUIRE(FlipbookSubImageIndex(0.45f, 100.0f, 4, 1, 10.0f) == Catch::Approx(0.5f));
}

TEST_CASE("LumeX render snapshot carries the flipbook sub-image index", "[lumex][runtime][flipbook]") {
    LumeXSystemAsset sys;
    LumeXEmitterAsset em;
    em.id = "Sheet";
    em.name = "Sheet";
    em.looping = false;
    em.spawnRate = 0.0f;
    em.maxParticles = 16;
    em.bursts.push_back({0.0f, 1, 1, 1.0f});
    em.shape = EmitterShape::Point;
    em.lifetimeMin = 1.0f;
    em.lifetimeMax = 1.0f;
    em.velocityMin = {0.0f, 0.0f, 0.0f};
    em.velocityMax = {0.0f, 0.0f, 0.0f};
    em.gravity = {0.0f, 0.0f, 0.0f};
    em.flipbookCols = 2;
    em.flipbookRows = 2;  // 4 frames
    em.flipbookFps = 0.0f;  // play once over life
    sys.emitters.push_back(em);

    LumeXService svc;
    SpawnDesc desc;
    desc.systemAsset = sys;
    InstanceHandle h = svc.CreateInstance(desc);
    REQUIRE(h.IsValid());

    std::vector<RenderParticleSprite> sprites;

    // Age ~0.1s: early in a 1s life, still on frame 0 of a 4-frame sheet.
    svc.Tick(0.1f);
    svc.CollectRenderSprites(h, sprites);
    REQUIRE(sprites.size() == 1);
    REQUIRE(sprites[0].subImageIndex < 1.0f);

    // Advance to ~0.6s total: 0.6 * 4 = 2.4 -> frame 2.
    sprites.clear();
    for (int i = 0; i < 5; ++i) svc.Tick(0.1f);
    svc.CollectRenderSprites(h, sprites);
    REQUIRE(sprites.size() == 1);
    REQUIRE(sprites[0].subImageIndex >= 2.0f);
    REQUIRE(sprites[0].subImageIndex < 4.0f);

    // A single-frame emitter never leaves frame 0.
    LumeXSystemAsset plain;
    LumeXEmitterAsset pe = em;
    pe.flipbookCols = 1;
    pe.flipbookRows = 1;
    plain.emitters = {pe};
    desc.systemAsset = plain;
    InstanceHandle h2 = svc.CreateInstance(desc);
    svc.Tick(0.1f);
    sprites.clear();
    svc.CollectRenderSprites(h2, sprites);
    REQUIRE(sprites.size() == 1);
    REQUIRE(sprites[0].subImageIndex == 0.0f);
}

TEST_CASE("LumeX vector field: trilinear sampling, serialization, and curl bake",
          "[lumex][assets][vectorfield]") {
    LumeXVectorFieldAsset field;
    field.dimX = 2;
    field.dimY = 2;
    field.dimZ = 2;
    field.boundsHalfExtents = {1.0f, 1.0f, 1.0f};
    field.vectors.assign(8, Math::Vec3{0.0f, 0.0f, 0.0f});
    // index = x + y*2 + z*4. Set the two x-edge corners of the (y=0,z=0) row.
    field.vectors[0] = {0.0f, 0.0f, 0.0f};   // (x0,y0,z0) at local (-1,-1,-1)
    field.vectors[1] = {10.0f, 0.0f, 0.0f};  // (x1,y0,z0) at local (+1,-1,-1)
    REQUIRE(field.IsValid());

    // Corners sample exactly; the x-midpoint interpolates halfway.
    REQUIRE(field.Sample({-1.0f, -1.0f, -1.0f}).x == Catch::Approx(0.0f));
    REQUIRE(field.Sample({1.0f, -1.0f, -1.0f}).x == Catch::Approx(10.0f));
    REQUIRE(field.Sample({0.0f, -1.0f, -1.0f}).x == Catch::Approx(5.0f));
    // Out-of-bounds clamps to the edge (no wrap/crash).
    REQUIRE(field.Sample({100.0f, -1.0f, -1.0f}).x == Catch::Approx(10.0f));

    // Empty field is inert.
    LumeXVectorFieldAsset empty;
    empty.vectors.clear();
    REQUIRE_FALSE(empty.IsValid());
    const Math::Vec3 z = empty.Sample({0.0f, 0.0f, 0.0f});
    REQUIRE(z.x == 0.0f);

    // Round-trip.
    const SerialValue enc = field.Serialize();
    LumeXVectorFieldAsset dec;
    REQUIRE(LumeXVectorFieldAsset::Deserialize(enc, dec));
    REQUIRE(dec.dimX == 2);
    REQUIRE(dec.vectors.size() == 8);
    REQUIRE(dec.Sample({0.0f, -1.0f, -1.0f}).x == Catch::Approx(5.0f));

    // Curl-noise bake produces a full, finite, non-trivial field.
    LumeXVectorFieldAsset curl = LumeXVectorFieldAsset::GenerateCurlNoise(8, {5.0f, 5.0f, 5.0f}, 0.3f, 2, 7);
    REQUIRE(curl.IsValid());
    REQUIRE(curl.vectors.size() == 512);
    f32 maxMag = 0.0f;
    for (const auto& v : curl.vectors)
        maxMag = std::max(maxMag, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
    REQUIRE(maxMag > 0.05f);
}

TEST_CASE("LumeX vector field drives particles as force and velocity match",
          "[lumex][runtime][vectorfield]") {
    auto makeSystem = [](f32 intensity, f32 tightness) {
        LumeXSystemAsset sys;
        LumeXEmitterAsset em;
        em.id = "Flow";
        em.looping = false;
        em.spawnRate = 0.0f;
        em.maxParticles = 8;
        em.bursts.push_back({0.0f, 1, 1, 1.0f});
        em.shape = EmitterShape::Point;
        em.lifetimeMin = 5.0f;
        em.lifetimeMax = 5.0f;
        em.velocityMin = {0.0f, 0.0f, 0.0f};
        em.velocityMax = {0.0f, 0.0f, 0.0f};
        em.gravity = {0.0f, 0.0f, 0.0f};
        em.drag = 0.0f;
        em.vectorFieldPath = "/Game/Field";
        em.vectorFieldIntensity = intensity;
        em.vectorFieldTightness = tightness;
        sys.emitters.push_back(em);
        return sys;
    };

    // Uniform field pointing +X.
    LumeXVectorFieldAsset field;
    field.dimX = field.dimY = field.dimZ = 2;
    field.boundsHalfExtents = {10.0f, 10.0f, 10.0f};
    field.vectors.assign(8, Math::Vec3{1.0f, 0.0f, 0.0f});

    std::vector<RenderParticleSprite> sprites;

    // Tightness 1: velocity is driven to exactly field * intensity.
    {
        LumeXService svc;
        SpawnDesc desc;
        desc.systemAsset = makeSystem(3.0f, 1.0f);
        desc.resolvedVectorFields["/Game/Field"] = field;
        InstanceHandle h = svc.CreateInstance(desc);
        svc.Tick(0.1f);
        svc.CollectRenderSprites(h, sprites);
        REQUIRE(sprites.size() == 1);
        REQUIRE(sprites[0].velocity.x == Catch::Approx(3.0f));
        REQUIRE(sprites[0].velocity.y == Catch::Approx(0.0f));
    }

    // Tightness 0: field acts as a force, so velocity ramps by intensity*dt.
    {
        sprites.clear();
        LumeXService svc;
        SpawnDesc desc;
        desc.systemAsset = makeSystem(3.0f, 0.0f);
        desc.resolvedVectorFields["/Game/Field"] = field;
        InstanceHandle h = svc.CreateInstance(desc);
        svc.Tick(0.1f);
        svc.CollectRenderSprites(h, sprites);
        REQUIRE(sprites.size() == 1);
        REQUIRE(sprites[0].velocity.x == Catch::Approx(0.3f));
    }

    // An unresolved path leaves the particle unaffected (no field applied).
    {
        sprites.clear();
        LumeXService svc;
        SpawnDesc desc;
        desc.systemAsset = makeSystem(3.0f, 1.0f);  // no resolvedVectorFields entry
        InstanceHandle h = svc.CreateInstance(desc);
        svc.Tick(0.1f);
        svc.CollectRenderSprites(h, sprites);
        REQUIRE(sprites.size() == 1);
        REQUIRE(sprites[0].velocity.x == Catch::Approx(0.0f));
    }
}

TEST_CASE("LumeX vector-field host resolution: procedural specs and file loading",
          "[lumex][assets][vectorfield][wiring]") {
    // Procedural "curl" spec bakes a valid, non-trivial field.
    LumeXVectorFieldAsset proc = ResolveLumeXVectorField("curl:0.4:3:16:6");
    REQUIRE(proc.IsValid());
    REQUIRE(proc.vectors.size() == 16u * 16u * 16u);
    REQUIRE(proc.boundsHalfExtents.x == Catch::Approx(6.0f));

    // Same spec resolves deterministically.
    LumeXVectorFieldAsset proc2 = ResolveLumeXVectorField("curl:0.4:3:16:6");
    REQUIRE(proc2.Sample({1.0f, 1.0f, 1.0f}).x == Catch::Approx(proc.Sample({1.0f, 1.0f, 1.0f}).x));

    // Unknown non-file path is inert.
    REQUIRE_FALSE(ResolveLumeXVectorField("/Game/DoesNotExist.lvf").IsValid());
    REQUIRE_FALSE(ResolveLumeXVectorField("").IsValid());

    // System-level resolution dedups and skips zero-intensity references.
    LumeXSystemAsset sys;
    LumeXEmitterAsset a;
    a.id = "A";
    a.vectorFieldPath = "curl";
    a.vectorFieldIntensity = 2.0f;
    LumeXEmitterAsset b = a;  // same path -> dedup
    b.id = "B";
    LumeXEmitterAsset c;
    c.id = "C";
    c.vectorFieldPath = "curl:1.0";  // different spec
    c.vectorFieldIntensity = 0.0f;   // disabled -> skipped
    sys.emitters = {a, b, c};
    std::unordered_map<std::string, LumeXVectorFieldAsset> resolved;
    ResolveLumeXVectorFields(sys, resolved);
    REQUIRE(resolved.size() == 1);
    REQUIRE(resolved.count("curl") == 1);
}

TEST_CASE("LumeX vector field loads from a .lvf file and drives the runtime end-to-end",
          "[lumex][runtime][vectorfield][wiring]") {
    namespace fs = std::filesystem;
    const fs::path file = fs::temp_directory_path() / "luma_lvf_wiring_test.lvf";

    // Author a uniform +X field and write it as a .lvf JSON document.
    LumeXVectorFieldAsset field;
    field.dimX = field.dimY = field.dimZ = 2;
    field.boundsHalfExtents = {10.0f, 10.0f, 10.0f};
    field.vectors.assign(8, Math::Vec3{1.0f, 0.0f, 0.0f});
    {
        std::ofstream out(file, std::ios::binary);
        REQUIRE(out.good());
        out << WriteJson(field.Serialize());
    }

    // The resolver loads it straight from disk by path.
    LumeXVectorFieldAsset loaded = ResolveLumeXVectorField(file.string());
    REQUIRE(loaded.IsValid());
    REQUIRE(loaded.Sample({0.0f, 0.0f, 0.0f}).x == Catch::Approx(1.0f));

    // End-to-end: a system referencing the file, resolved the way the hosts do,
    // drives particle velocity.
    LumeXSystemAsset sys;
    LumeXEmitterAsset em;
    em.id = "Flow";
    em.looping = false;
    em.spawnRate = 0.0f;
    em.maxParticles = 8;
    em.bursts.push_back({0.0f, 1, 1, 1.0f});
    em.shape = EmitterShape::Point;
    em.lifetimeMin = em.lifetimeMax = 5.0f;
    em.velocityMin = em.velocityMax = {0.0f, 0.0f, 0.0f};
    em.gravity = {0.0f, 0.0f, 0.0f};
    em.drag = 0.0f;
    em.vectorFieldPath = file.string();
    em.vectorFieldIntensity = 4.0f;
    em.vectorFieldTightness = 1.0f;
    sys.emitters.push_back(em);

    LumeXService svc;
    SpawnDesc desc;
    desc.systemAsset = sys;
    ResolveLumeXVectorFields(desc.systemAsset, desc.resolvedVectorFields);  // what hosts do
    REQUIRE(desc.resolvedVectorFields.size() == 1);

    InstanceHandle h = svc.CreateInstance(desc);
    svc.Tick(0.1f);
    std::vector<RenderParticleSprite> sprites;
    svc.CollectRenderSprites(h, sprites);
    REQUIRE(sprites.size() == 1);
    REQUIRE(sprites[0].velocity.x == Catch::Approx(4.0f));

    std::error_code ec;
    fs::remove(file, ec);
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
