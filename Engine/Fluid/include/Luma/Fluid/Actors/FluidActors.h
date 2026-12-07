#pragma once

#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/EntityTemplates.h"

namespace Luma::Fluid {
Entity SpawnFluidDomain(Scene& scene, std::string name, Math::Vec3 position);
Entity SpawnFluidOcean(Scene& scene, std::string name, Math::Vec3 position);
Entity SpawnFluidShallowWater(Scene& scene, std::string name, Math::Vec3 position);
// River / lake (empty SplineComponent, not generated) or rectangle water area.
Entity SpawnFluidWaterBody(Scene& scene, std::string name, Math::Vec3 position, ShallowWaterShape shape);
Entity SpawnFluidEmitter(Scene& scene, std::string name, Math::Vec3 position);
Entity SpawnFluidDrain(Scene& scene, std::string name, Math::Vec3 position);
RegistrationSet RegisterFluidActorTemplates(EntityTemplateRegistry& registry);
}  // namespace Luma::Fluid
