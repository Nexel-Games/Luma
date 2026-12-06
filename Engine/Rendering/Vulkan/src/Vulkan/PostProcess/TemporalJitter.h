#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma {

// Temporal AA jitter helpers (renderer-internal; pure math, unit-tested).

// Radical inverse (van der Corput) in the given base — the Halton sequence.
f32 Halton(u32 index, u32 base);

// Sub-pixel jitter offset in pixels for a frame, in [-0.5, 0.5], using
// Halton(2,3). The sequence repeats with period 8.
Math::Vec2 JitterOffsetPixels(u64 frameIndex);

// Return `proj` with a sub-pixel jitter added. The pixel offset is converted to
// a clip-space shift (NDC spans 2 over `width`/`height` pixels) and added to the
// projection's (row0,col2)/(row1,col2) terms so clip.xy += offset * clip.w.
Math::Mat4 ApplyJitter(const Math::Mat4& proj, Math::Vec2 offsetPixels, u32 width, u32 height);

}  // namespace Luma
