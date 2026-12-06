#pragma once

#include "Luma/Core/Types.h"

namespace Luma {

// Combine material AO with screen-space AO for the ambient term. When SSAO is
// disabled, returns the material AO unchanged (the default-path, no-op case).
// Mirrored by the lighting shader. Unit-tested. The sample count is taken
// directly from PostProcessComponent::ssaoSamples (no separate tier mapping).
f32 CombineAmbientOcclusion(f32 materialAO, f32 ssao, bool ssaoEnabled);

}  // namespace Luma
