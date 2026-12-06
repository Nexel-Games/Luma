#include "Luma/Waterscape/Actors/WaterActors.h"

#include "Luma/Scene/Components.h"
#include "Luma/Waterscape/Components/WaterComponents.h"

namespace Luma::Waterscape {

namespace {
Entity CreateWaterEntity(Scene& scene, std::string name, Math::Vec3 pos) {
    Entity e = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(e).position = pos;
    return e;
}
}  // namespace

Entity SpawnWaterBodyOcean(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateWaterEntity(scene, std::move(name), position);
    auto& wb = scene.Registry().emplace<WaterBodyComponent>(e);
    wb.kind = WaterBodyKind::Ocean;
    wb.infiniteExtent = true;
    wb.waterDepth = 100.0f;
    wb.density = 1025.0f;
    wb.waveAmplitude = 0.75f;
    wb.waveFrequency = 0.12f;
    wb.flowSpeed = 1.2f;
    scene.Registry().emplace<WaterSurfaceComponent>(e);
    scene.Registry().emplace<UnderwaterEffectsComponent>(e);
    return e;
}

Entity SpawnWaterBodyLake(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateWaterEntity(scene, std::move(name), position);
    auto& wb = scene.Registry().emplace<WaterBodyComponent>(e);
    wb.kind = WaterBodyKind::Lake;
    wb.boundsHalfExtents = {60.0f, 15.0f, 60.0f};
    wb.waterDepth = 20.0f;
    wb.density = 1000.0f;
    wb.waveAmplitude = 0.2f;
    wb.waveFrequency = 0.3f;
    wb.flowSpeed = 0.2f;
    scene.Registry().emplace<WaterSurfaceComponent>(e);
    scene.Registry().emplace<UnderwaterEffectsComponent>(e);
    return e;
}

Entity SpawnWaterBodyRiver(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateWaterEntity(scene, std::move(name), position);
    auto& wb = scene.Registry().emplace<WaterBodyComponent>(e);
    wb.kind = WaterBodyKind::River;
    wb.boundsHalfExtents = {20.0f, 10.0f, 80.0f};
    wb.waterDepth = 5.0f;
    wb.density = 1000.0f;
    wb.waveAmplitude = 0.12f;
    wb.flowSpeed = 3.0f;
    scene.Registry().emplace<WaterSurfaceComponent>(e);
    scene.Registry().emplace<WaterSplineComponent>(e);
    scene.Registry().emplace<WaterFlowComponent>(e).flowSpeed = 3.0f;
    scene.Registry().emplace<UnderwaterEffectsComponent>(e);
    return e;
}

Entity SpawnWaterBodyPond(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateWaterEntity(scene, std::move(name), position);
    auto& wb = scene.Registry().emplace<WaterBodyComponent>(e);
    wb.kind = WaterBodyKind::Pond;
    wb.boundsHalfExtents = {15.0f, 5.0f, 15.0f};
    wb.waterDepth = 3.0f;
    wb.density = 1000.0f;
    wb.waveAmplitude = 0.05f;
    wb.flowSpeed = 0.05f;
    scene.Registry().emplace<WaterSurfaceComponent>(e);
    return e;
}

Entity SpawnWaterBodyCustom(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateWaterEntity(scene, std::move(name), position);
    auto& wb = scene.Registry().emplace<WaterBodyComponent>(e);
    wb.kind = WaterBodyKind::Custom;
    scene.Registry().emplace<WaterSurfaceComponent>(e);
    return e;
}

Entity SpawnWaterVolume(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateWaterEntity(scene, std::move(name), position);
    auto& wb = scene.Registry().emplace<WaterBodyComponent>(e);
    wb.kind = WaterBodyKind::Volume;
    wb.boundsHalfExtents = {20.0f, 10.0f, 20.0f};
    wb.waveAmplitude = 0.0f;
    scene.Registry().emplace<UnderwaterEffectsComponent>(e);
    return e;
}

Entity SpawnWaterExclusionVolume(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateWaterEntity(scene, std::move(name), position);
    scene.Registry().emplace<WaterExclusionVolumeComponent>(e);
    return e;
}

RegistrationSet RegisterWaterActorTemplates(EntityTemplateRegistry& registry) {
    RegistrationSet set;
    auto reg = [&](std::string id, std::string display, std::function<Entity(Scene&, const EntityTemplateContext&)> fn) {
        EntityTemplate t;
        t.id = std::move(id);
        t.displayName = std::move(display);
        t.category = "Water System";
        t.icon = "Water";
        t.owner = "WaterSystem";
        t.create = std::move(fn);
        set.Add(registry.Register(std::move(t)));
    };

    auto staggerPos = [](const EntityTemplateContext& ctx) -> Math::Vec3 {
        return {static_cast<f32>((ctx.index - 1) * 5), 0.0f, 0.0f};
    };

    reg("Waterscape.Ocean", "Water Body Ocean", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnWaterBodyOcean(s, "WaterBodyOcean", staggerPos(ctx));
    });
    reg("Waterscape.Lake", "Water Body Lake", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnWaterBodyLake(s, "WaterBodyLake", staggerPos(ctx));
    });
    reg("Waterscape.River", "Water Body River", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnWaterBodyRiver(s, "WaterBodyRiver", staggerPos(ctx));
    });
    reg("Waterscape.Pond", "Water Body Pond", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnWaterBodyPond(s, "WaterBodyPond", staggerPos(ctx));
    });
    reg("Waterscape.Custom", "Water Body Custom", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnWaterBodyCustom(s, "WaterBodyCustom", staggerPos(ctx));
    });
    reg("Waterscape.Volume", "Water Volume", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnWaterVolume(s, "WaterVolume", staggerPos(ctx));
    });
    reg("Waterscape.ExclusionVolume", "Water Exclusion Volume", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnWaterExclusionVolume(s, "WaterExclusionVolume", staggerPos(ctx));
    });
    return set;
}

}  // namespace Luma::Waterscape
