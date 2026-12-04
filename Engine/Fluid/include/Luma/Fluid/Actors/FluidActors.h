#pragma once

#include "Luma/Math/Math.h"
#include "Luma/Scene/EntityTemplates.h"

namespace Luma::Fluid {
Entity SpawnFluidDomain(Scene& scene, std::string name, Math::Vec3 position);
RegistrationSet RegisterFluidActorTemplates(EntityTemplateRegistry& registry);
}  // namespace Luma::Fluid
