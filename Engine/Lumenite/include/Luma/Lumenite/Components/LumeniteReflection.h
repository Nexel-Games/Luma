#pragma once

#include "Luma/Lumenite/Components/LumeniteComponents.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Serialization/Reflection.h"

namespace Luma {

template <>
const TypeInfo<Lumenite::LumeniteVolumeComponent>& GetTypeInfo<Lumenite::LumeniteVolumeComponent>();
template <>
const TypeInfo<Lumenite::LumeniteProbeVolumeComponent>& GetTypeInfo<Lumenite::LumeniteProbeVolumeComponent>();
template <>
const TypeInfo<Lumenite::LumeniteSettingsComponent>& GetTypeInfo<Lumenite::LumeniteSettingsComponent>();
template <>
const TypeInfo<Lumenite::LumeniteSceneCaptureComponent>& GetTypeInfo<Lumenite::LumeniteSceneCaptureComponent>();
template <>
const TypeInfo<Lumenite::LumeniteExclusionVolumeComponent>& GetTypeInfo<Lumenite::LumeniteExclusionVolumeComponent>();

}  // namespace Luma

namespace Luma::Lumenite {

RegistrationSet RegisterLumeniteComponents(ComponentRegistry& registry);

}  // namespace Luma::Lumenite
