#include "Luma/Lumenite/Actors/LumeniteActors.h"

#include "Luma/Lumenite/Components/LumeniteComponents.h"
#include "Luma/Scene/Components.h"

namespace Luma::Lumenite {

namespace {
Entity CreateLumeniteEntity(Scene& scene, std::string name, Math::Vec3 pos) {
    Entity e = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(e).position = pos;
    return e;
}
}  // namespace

Entity SpawnLumeniteVolume(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateLumeniteEntity(scene, std::move(name), position);
    scene.Registry().emplace<LumeniteVolumeComponent>(e);
    scene.Registry().emplace<LumeniteSettingsComponent>(e);
    return e;
}

Entity SpawnLumeniteProbeVolume(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateLumeniteEntity(scene, std::move(name), position);
    scene.Registry().emplace<LumeniteProbeVolumeComponent>(e);
    return e;
}

Entity SpawnLumeniteExclusionVolume(Scene& scene, std::string name, Math::Vec3 position) {
    Entity e = CreateLumeniteEntity(scene, std::move(name), position);
    scene.Registry().emplace<LumeniteExclusionVolumeComponent>(e);
    return e;
}

RegistrationSet RegisterLumeniteActorTemplates(EntityTemplateRegistry& registry) {
    RegistrationSet set;
    auto reg = [&](std::string id, std::string display,
                   std::function<Entity(Scene&, const EntityTemplateContext&)> fn) {
        EntityTemplate t;
        t.id = std::move(id);
        t.displayName = std::move(display);
        t.category = "Lighting";
        t.icon = "Light";
        t.owner = "Lumenite";
        t.create = std::move(fn);
        set.Add(registry.Register(std::move(t)));
    };

    auto staggerPos = [](const EntityTemplateContext& ctx) -> Math::Vec3 {
        return {static_cast<f32>((ctx.index - 1) * 4), 0.0f, 0.0f};
    };

    reg("Lumenite.Volume", "Lumenite Volume", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnLumeniteVolume(s, "LumeniteVolume", staggerPos(ctx));
    });
    reg("Lumenite.ProbeVolume", "Lumenite Probe Volume", [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
        return SpawnLumeniteProbeVolume(s, "LumeniteProbeVolume", staggerPos(ctx));
    });
    reg("Lumenite.ExclusionVolume", "Lumenite Exclusion Volume",
        [staggerPos](Scene& s, const EntityTemplateContext& ctx) {
            return SpawnLumeniteExclusionVolume(s, "LumeniteExclusionVolume", staggerPos(ctx));
        });
    return set;
}

}  // namespace Luma::Lumenite
