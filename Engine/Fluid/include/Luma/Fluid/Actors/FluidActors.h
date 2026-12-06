#pragma once

#include "Luma/Math/Math.h"
#include "Luma/Scene/EntityTemplates.h"

namespace Luma::Fluid {
Entity SpawnFluidDomain(Scene& scene, std::string name, Math::Vec3 position);
Entity SpawnFluidOcean(Scene& scene, std::string name, Math::Vec3 position);
Entity SpawnFluidShallowWater(Scene& scene, std::string name, Math::Vec3 position);
Entity SpawnFluidEmitter(Scene& scene, std::string name, Math::Vec3 position);
Entity SpawnFluidDrain(Scene& scene, std::string name, Math::Vec3 position);
RegistrationSet RegisterFluidActorTemplates(EntityTemplateRegistry& registry);
}  // namespace Luma::Fluid
