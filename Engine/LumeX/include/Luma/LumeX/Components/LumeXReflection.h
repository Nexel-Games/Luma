#pragma once

#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Serialization/Reflection.h"

namespace Luma {

// Component user-parameter overrides <-> {"Name": {"type": "...", "value": ...}}
// (same per-value form as a .lumex asset's userParameters).
template <>
struct SerialTraits<LumeX::LumeXParameterOverrides> {
    static SerialValue Write(const LumeX::LumeXParameterOverrides& v);
    static void Read(const SerialValue& s, LumeX::LumeXParameterOverrides& v);
};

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
