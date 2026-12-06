#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma {

// Pure TAA resolve math, mirrored by taa_resolve.frag and unit-tested. The
// Vulkan TAA pass itself is recorded inline in VulkanDeferredRenderer (like the
// FXAA pass).

// Clamp a history color into the current-frame neighborhood AABB [lo, hi]
// (per-channel). This suppresses ghosting: history that no longer resembles the
// local current colors is pulled back toward them.
Math::Vec3 ClipHistoryToNeighborhood(const Math::Vec3& history, const Math::Vec3& lo,
                                     const Math::Vec3& hi);

// Blend current with neighborhood-clipped history by historyWeight in [0,1]:
// weight 0 => current only (TAA off / no valid history), higher => more history.
Math::Vec3 ResolveTaaColor(const Math::Vec3& current, const Math::Vec3& history,
                           const Math::Vec3& lo, const Math::Vec3& hi, f32 historyWeight);

}  // namespace Luma
