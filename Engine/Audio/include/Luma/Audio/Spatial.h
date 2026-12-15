#pragma once

#include "Luma/Audio/AudioTypes.h"
#include "Luma/Core/Types.h"

// Pure distance-attenuation math, matching the curves the backend applies at
// runtime. The engine lets the backend spatialize live sources (so there is no
// double attenuation), but this function is used for the 2D/headless gain
// fallback, for editor previews, and as the unit-testable reference for the
// models. Formulas follow miniaudio's attenuation curves.

namespace Luma::Audio {

// Linear gain multiplier in [minGain, maxGain] for a source `distance` metres
// from the listener, under `a`. `distance` is clamped to [minDistance, ...].
f32 AttenuationGain(const Attenuation& a, f32 distance) noexcept;

}  // namespace Luma::Audio
