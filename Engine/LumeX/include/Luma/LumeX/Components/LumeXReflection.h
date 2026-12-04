#pragma once

#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Serialization/Reflection.h"

namespace Luma {

template <>
const TypeInfo<LumeX::LumeXComponent>& GetTypeInfo<LumeX::LumeXComponent>();
template <>
const TypeInfo<LumeX::LumeXEmitterComponent>& GetTypeInfo<LumeX::LumeXEmitterComponent>();
template <>
const TypeInfo<LumeX::LumeXForceComponent>& GetTypeInfo<LumeX::LumeXForceComponent>();
template <>
const TypeInfo<LumeX::LumeXKillVolumeComponent>& GetTypeInfo<LumeX::LumeXKillVolumeComponent>();
template <>
const TypeInfo<LumeX::LumeXCollisionComponent>& GetTypeInfo<LumeX::LumeXCollisionComponent>();
template <>
const TypeInfo<LumeX::LumeXTrailComponent>& GetTypeInfo<LumeX::LumeXTrailComponent>();
template <>
const TypeInfo<LumeX::LumeXBeamComponent>& GetTypeInfo<LumeX::LumeXBeamComponent>();
template <>
const TypeInfo<LumeX::LumeXWeatherComponent>& GetTypeInfo<LumeX::LumeXWeatherComponent>();

}  // namespace Luma

namespace Luma::LumeX {

RegistrationSet RegisterLumeXComponents(ComponentRegistry& registry);

}  // namespace Luma::LumeX
