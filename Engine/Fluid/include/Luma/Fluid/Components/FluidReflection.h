#pragma once

#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Serialization/Reflection.h"

namespace Luma {
template <> const TypeInfo<Fluid::FluidDomainComponent>& GetTypeInfo<Fluid::FluidDomainComponent>();
template <> const TypeInfo<Fluid::FluidEmitterComponent>& GetTypeInfo<Fluid::FluidEmitterComponent>();
}

namespace Luma::Fluid { RegistrationSet RegisterFluidComponents(ComponentRegistry& registry); }
