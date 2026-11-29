#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma {

// Color-grading parameters. Neutral (no-op) values: saturation=1, contrast=1,
// gamma=1, tint=(1,1,1), temperature=0, tintStrength=0. `enabled=false` bypasses.
struct GradeParams {
    bool enabled = false;
    f32 saturation = 1.0f;
    f32 contrast = 1.0f;
    f32 gamma = 1.0f;
    Math::Vec3 tint{1.0f, 1.0f, 1.0f};
    f32 temperature = 0.0f;   // -1..1 (cool..warm)
    f32 tintStrength = 0.0f;  // 0..1
};

// Grade a (scene-referred, exposed) linear color. Order: white balance
// (temperature) -> tint -> saturation -> contrast -> gamma. Mirrored by
// bloom_composite.frag. Unit-tested.
Math::Vec3 ApplyColorGrade(const Math::Vec3& linear, const GradeParams& p);

}  // namespace Luma
