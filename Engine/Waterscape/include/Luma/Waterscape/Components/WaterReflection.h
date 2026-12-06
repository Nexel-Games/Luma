#pragma once

#include "Luma/Core/Registration.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Serialization/Reflection.h"
#include "Luma/Waterscape/Components/WaterComponents.h"

namespace Luma {

template <>
const TypeInfo<Waterscape::WaterBodyComponent>& GetTypeInfo<Waterscape::WaterBodyComponent>();
template <>
const TypeInfo<Waterscape::WaterSurfaceComponent>& GetTypeInfo<Waterscape::WaterSurfaceComponent>();
template <>
const TypeInfo<Waterscape::WaterSplineComponent>& GetTypeInfo<Waterscape::WaterSplineComponent>();
template <>
const TypeInfo<Waterscape::BuoyancyComponent>& GetTypeInfo<Waterscape::BuoyancyComponent>();
template <>
const TypeInfo<Waterscape::WaterInteractionComponent>& GetTypeInfo<Waterscape::WaterInteractionComponent>();
template <>
const TypeInfo<Waterscape::WaterFlowComponent>& GetTypeInfo<Waterscape::WaterFlowComponent>();
template <>
const TypeInfo<Waterscape::SwimmingComponent>& GetTypeInfo<Waterscape::SwimmingComponent>();
template <>
const TypeInfo<Waterscape::UnderwaterEffectsComponent>& GetTypeInfo<Waterscape::UnderwaterEffectsComponent>();
template <>
const TypeInfo<Waterscape::WaterExclusionVolumeComponent>& GetTypeInfo<Waterscape::WaterExclusionVolumeComponent>();

namespace Waterscape {
RegistrationSet RegisterWaterComponents(ComponentRegistry& registry);
}  // namespace Waterscape

}  // namespace Luma
