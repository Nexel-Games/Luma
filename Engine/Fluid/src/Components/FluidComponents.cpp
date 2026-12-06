#include "Luma/Fluid/Components/FluidReflection.h"

namespace Luma::Fluid {
namespace { ComponentDesc Desc(std::string id, std::string name, std::string tip) {
    ComponentDesc d; d.id = std::move(id); d.displayName = std::move(name); d.category = "Waterscape";
    d.tooltip = std::move(tip); d.icon = "Water"; d.owner = "Waterscape"; return d;
} }
RegistrationSet RegisterFluidComponents(ComponentRegistry& registry) {
    RegistrationSet set;
    set.Add(registry.Register<FluidDomainComponent>(Desc("FluidDomain", "Waterscape Fluid Domain", "Owns a particle-fluid simulation domain.")));
    set.Add(registry.Register<FluidOceanComponent>(Desc("FluidOcean", "Waterscape Ocean", "Open ocean: GPU spectral waves to the horizon, shaded as fluid water.")));
    set.Add(registry.Register<FluidShallowWaterComponent>(Desc("FluidShallowWater", "Waterscape Shallow Water", "GPU shallow-water simulation region: rivers, lakes, floods; flows downhill and around obstacles.")));
    set.Add(registry.Register<FluidBuoyancyComponent>(Desc("FluidBuoyancy", "Waterscape Buoyancy", "Floats a rigid body on the fluid ocean's waves.")));
    set.Add(registry.Register<FluidWaterInteractionComponent>(Desc("FluidWaterInteraction", "Waterscape Water Interaction", "Makes the object disturb the ocean surface: ripples, waterline foam, wake and an impact splash ring.")));
    set.Add(registry.Register<FluidEmitterComponent>(Desc("FluidEmitter", "Waterscape Water Source", "Inlet: pushes water into the containing fluid domain (drained water re-enters here).")));
    set.Add(registry.Register<FluidDrainComponent>(Desc("FluidDrain", "Waterscape Drain", "Outlet: water entering this box leaves the domain and re-enters at an emitter.")));
    return set;
}
}  // namespace Luma::Fluid
