#include "Luma/Fluid/Actors/FluidActors.h"

#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Scene/Components.h"

namespace Luma::Fluid {
Entity SpawnFluidDomain(Scene& scene, std::string name, Math::Vec3 position) {
    Entity entity = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(entity).position = position;
    scene.Registry().emplace<FluidDomainComponent>(entity);
    return entity;
}
Entity SpawnFluidOcean(Scene& scene, std::string name, Math::Vec3 position) {
    Entity entity = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(entity).position = position;
    scene.Registry().emplace<FluidOceanComponent>(entity);
    return entity;
}
Entity SpawnFluidShallowWater(Scene& scene, std::string name, Math::Vec3 position) {
    Entity entity = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(entity).position = position;
    scene.Registry().emplace<FluidShallowWaterComponent>(entity);
    return entity;
}
Entity SpawnFluidEmitter(Scene& scene, std::string name, Math::Vec3 position) {
    Entity entity = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(entity).position = position;
    scene.Registry().emplace<FluidEmitterComponent>(entity);
    return entity;
}
Entity SpawnFluidDrain(Scene& scene, std::string name, Math::Vec3 position) {
    Entity entity = scene.CreateEntity(std::move(name));
    scene.Registry().get<TransformComponent>(entity).position = position;
    scene.Registry().emplace<FluidDrainComponent>(entity);
    return entity;
}
RegistrationSet RegisterFluidActorTemplates(EntityTemplateRegistry& registry) {
    RegistrationSet set;
    EntityTemplate domain;
    domain.id = "Fluid.Domain";
    domain.displayName = "Fluid Simulation Domain";
    domain.category = "Waterscape";
    domain.icon = "Water";
    domain.owner = "Waterscape";
    domain.create = [](Scene& scene, const EntityTemplateContext& context) {
        return SpawnFluidDomain(scene, "FluidDomain", {static_cast<f32>((context.index - 1) * 4), 2.5f, 0.0f});
    };
    set.Add(registry.Register(std::move(domain)));
    EntityTemplate ocean;
    ocean.id = "Fluid.Ocean";
    ocean.displayName = "Ocean";
    ocean.category = "Waterscape";
    ocean.icon = "Water";
    ocean.owner = "Waterscape";
    ocean.create = [](Scene& scene, const EntityTemplateContext&) {
        return SpawnFluidOcean(scene, "FluidOcean", {0.0f, 0.0f, 0.0f});
    };
    set.Add(registry.Register(std::move(ocean)));
    EntityTemplate shallow;
    shallow.id = "Fluid.ShallowWater";
    shallow.displayName = "Shallow Water (River / Lake / Flood)";
    shallow.category = "Waterscape";
    shallow.icon = "Water";
    shallow.owner = "Waterscape";
    shallow.create = [](Scene& scene, const EntityTemplateContext&) {
        return SpawnFluidShallowWater(scene, "ShallowWater", {0.0f, 0.0f, 0.0f});
    };
    set.Add(registry.Register(std::move(shallow)));
    EntityTemplate emitter;
    emitter.id = "Fluid.Emitter";
    emitter.displayName = "Water Source";
    emitter.category = "Waterscape";
    emitter.icon = "Water";
    emitter.owner = "Waterscape";
    emitter.create = [](Scene& scene, const EntityTemplateContext&) {
        return SpawnFluidEmitter(scene, "FluidEmitter", {0.0f, 2.5f, 0.0f});
    };
    set.Add(registry.Register(std::move(emitter)));
    EntityTemplate drain;
    drain.id = "Fluid.Drain";
    drain.displayName = "Water Drain";
    drain.category = "Waterscape";
    drain.icon = "Water";
    drain.owner = "Waterscape";
    drain.create = [](Scene& scene, const EntityTemplateContext&) {
        return SpawnFluidDrain(scene, "FluidDrain", {0.0f, 0.5f, 0.0f});
    };
    set.Add(registry.Register(std::move(drain)));
    return set;
}
}  // namespace Luma::Fluid
