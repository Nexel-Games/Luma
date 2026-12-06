#pragma once

#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/RHI/Renderer.h"

namespace Luma {

class Scene;

// Exports the scene's CRXSH collision shapes to the GPU fluid solver: every
// non-trigger Box/Sphere/Capsule collider and every physics character capsule
// whose world bounds overlap [boundsMin, boundsMax] is appended to `out` as a
// FluidCollider. Shapes are taken from the entity Transform exactly as the
// physics scene uses them (position + rotation, |scale| applied to the extents).
// Called every frame, so kinematic/dynamic bodies push water as they move;
// surface velocity is not exported yet (water is displaced, not dragged).
// Returns the number of shapes appended.
u32 CollectFluidColliders(const Scene& scene, const Math::Vec3& boundsMin,
                          const Math::Vec3& boundsMax, std::vector<FluidCollider>& out);

}  // namespace Luma
