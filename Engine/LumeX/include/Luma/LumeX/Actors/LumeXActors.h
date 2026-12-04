#pragma once

#include <string>

#include "Luma/Math/Math.h"
#include "Luma/Scene/EntityTemplates.h"
#include "Luma/Scene/Scene.h"

namespace Luma::LumeX {

Entity SpawnLumeXSystemActor(Scene& scene, std::string name = "LumeXSystem",
                              std::string templatePreset = "FX_Fire",
                              Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnLumeXForceField(Scene& scene, std::string name = "LumeXForceField",
                            Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnLumeXKillVolume(Scene& scene, std::string name = "LumeXKillVolume",
                            Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnLumeXWeatherVolume(Scene& scene, std::string name = "LumeXWeatherVolume",
                               Math::Vec3 position = {0.0f, 0.0f, 0.0f});

RegistrationSet RegisterLumeXActorTemplates(EntityTemplateRegistry& registry);

}  // namespace Luma::LumeX
