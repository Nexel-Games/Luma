#pragma once

#include <string>

#include "Luma/Math/Math.h"
#include "Luma/Scene/EntityTemplates.h"
#include "Luma/Scene/Scene.h"

namespace Luma::Lumenite {

Entity SpawnLumeniteVolume(Scene& scene, std::string name = "LumeniteVolume",
                           Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnLumeniteProbeVolume(Scene& scene, std::string name = "LumeniteProbeVolume",
                                Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnLumeniteExclusionVolume(Scene& scene, std::string name = "LumeniteExclusionVolume",
                                    Math::Vec3 position = {0.0f, 0.0f, 0.0f});

RegistrationSet RegisterLumeniteActorTemplates(EntityTemplateRegistry& registry);

}  // namespace Luma::Lumenite
