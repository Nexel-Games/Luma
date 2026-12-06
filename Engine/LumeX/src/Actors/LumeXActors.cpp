#include "Luma/LumeX/Actors/LumeXActors.h"

#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/Scene/Components.h"

namespace Luma::LumeX {

namespace {
Entity CreateFxEntity(Scene& scene, std::string name, Math::Vec3 pos) {
    Entity e = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(e).position = pos;
    return e;
}
}  // namespace

Entity SpawnLumeXSystemActor(Scene& scene, std::string name, std::string templatePreset, Math::Vec3 position) {
    Entity e = CreateFxEntity(scene, std::move(name), position);
    auto& comp = scene.Registry().emplace<LumeXComponent>(e);
    comp.templatePreset = std::move(templatePreset);
    return e;
}

Entity SpawnLumeXForceField(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateFxEntity(scene, std::move(name), position);
    scene.Registry().emplace<LumeXForceComponent>(e);
    return e;
}

Entity SpawnLumeXKillVolume(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateFxEntity(scene, std::move(name), position);
    scene.Registry().emplace<LumeXKillVolumeComponent>(e);
    return e;
}

Entity SpawnLumeXWeatherVolume(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateFxEntity(scene, std::move(name), position);
    scene.Registry().emplace<LumeXWeatherComponent>(e);
    auto& fx = scene.Registry().emplace<LumeXComponent>(e);
    fx.templatePreset = "FX_Rain";
    return e;
}

RegistrationSet RegisterLumeXActorTemplates(EntityTemplateRegistry& registry) {
    RegistrationSet set;
    auto reg = [&](std::string id, std::string display,
                   std::function<Entity(Scene&, const EntityTemplateContext&)> fn) {
        EntityTemplate t;
        t.id = std::move(id);
        t.displayName = std::move(display);
        t.category = "Visual Effects (LumeX)";
        t.icon = "Sphere";
        t.owner = "LumeX";
        t.create = std::move(fn);
        set.Add(registry.Register(std::move(t)));
    };

    auto staggerPos = [](const EntityTemplateContext& ctx) -> Math::Vec3 {
        return {static_cast<f32>((ctx.index - 1) * 4), 0.0f, 0.0f};
    };

    reg("LumeX.System", "LumeX System Actor", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnLumeXSystemActor(s, "LumeXSystem", "FX_Fire", staggerPos(ctx));
    });
    reg("LumeX.ForceField", "LumeX Force Field", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnLumeXForceField(s, "LumeXForceField", staggerPos(ctx));
    });
    reg("LumeX.KillVolume", "LumeX Kill Volume", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnLumeXKillVolume(s, "LumeXKillVolume", staggerPos(ctx));
    });
    reg("LumeX.WeatherVolume", "LumeX Weather Volume", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnLumeXWeatherVolume(s, "LumeXWeatherVolume", staggerPos(ctx));
    });
    return set;
}

}  // namespace Luma::LumeX
