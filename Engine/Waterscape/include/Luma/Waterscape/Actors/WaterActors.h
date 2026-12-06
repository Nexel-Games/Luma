#pragma once

#include <string>

#include "Luma/Core/Registration.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/EntityTemplates.h"
#include "Luma/Scene/Scene.h"

namespace Luma::Waterscape {

// Actor factory functions for all 7 required Waterscape actors.
Entity SpawnWaterBodyOcean(Scene& scene, std::string name = "WaterBodyOcean",
                           Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnWaterBodyLake(Scene& scene, std::string name = "WaterBodyLake",
                          Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnWaterBodyRiver(Scene& scene, std::string name = "WaterBodyRiver",
                           Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnWaterBodyPond(Scene& scene, std::string name = "WaterBodyPond",
                          Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnWaterBodyCustom(Scene& scene, std::string name = "WaterBodyCustom",
                            Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnWaterVolume(Scene& scene, std::string name = "WaterVolume",
                        Math::Vec3 position = {0.0f, 0.0f, 0.0f});
Entity SpawnWaterExclusionVolume(Scene& scene, std::string name = "WaterExclusionVolume",
                                 Math::Vec3 position = {0.0f, 0.0f, 0.0f});

RegistrationSet RegisterWaterActorTemplates(EntityTemplateRegistry& registry);

}  // namespace Luma::Waterscape
