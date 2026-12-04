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
RegistrationSet RegisterFluidActorTemplates(EntityTemplateRegistry& registry) {
    RegistrationSet set;
    EntityTemplate domain;
    domain.id = "Fluid.Domain";
    domain.displayName = "Fluid Domain";
    domain.category = "Fluid";
    domain.icon = "Water";
    domain.owner = "Fluid";
    domain.create = [](Scene& scene, const EntityTemplateContext& context) {
        return SpawnFluidDomain(scene, "FluidDomain", {static_cast<f32>((context.index - 1) * 4), 2.5f, 0.0f});
    };
    set.Add(registry.Register(std::move(domain)));
    return set;
}
}  // namespace Luma::Fluid
