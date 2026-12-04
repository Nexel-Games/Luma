#include "Luma/Fluid/Components/FluidReflection.h"

namespace Luma::Fluid {
namespace { ComponentDesc Desc(std::string id, std::string name, std::string tip) {
    ComponentDesc d; d.id = std::move(id); d.displayName = std::move(name); d.category = "Fluid";
    d.tooltip = std::move(tip); d.icon = "Water"; d.owner = "Engine.Fluid"; return d;
} }
RegistrationSet RegisterFluidComponents(ComponentRegistry& registry) {
    RegistrationSet set;
    set.Add(registry.Register<FluidDomainComponent>(Desc("FluidDomain", "Fluid Domain", "Owns a particle-fluid simulation domain.")));
    set.Add(registry.Register<FluidEmitterComponent>(Desc("FluidEmitter", "Fluid Emitter", "Emits particles into the containing fluid domain.")));
    return set;
}
}  // namespace Luma::Fluid
