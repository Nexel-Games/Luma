#pragma once

#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Serialization/Reflection.h"

namespace Luma {
template <> const TypeInfo<Fluid::FluidDomainComponent>& GetTypeInfo<Fluid::FluidDomainComponent>();
template <> const TypeInfo<Fluid::FluidOceanComponent>& GetTypeInfo<Fluid::FluidOceanComponent>();
template <> const TypeInfo<Fluid::FluidDrainComponent>& GetTypeInfo<Fluid::FluidDrainComponent>();
template <> const TypeInfo<Fluid::FluidEmitterComponent>& GetTypeInfo<Fluid::FluidEmitterComponent>();
template <> const TypeInfo<Fluid::FluidBuoyancyComponent>& GetTypeInfo<Fluid::FluidBuoyancyComponent>();
template <> const TypeInfo<Fluid::FluidShallowWaterComponent>& GetTypeInfo<Fluid::FluidShallowWaterComponent>();
template <> const TypeInfo<Fluid::FluidWaterInteractionComponent>& GetTypeInfo<Fluid::FluidWaterInteractionComponent>();
}

namespace Luma::Fluid { RegistrationSet RegisterFluidComponents(ComponentRegistry& registry); }
