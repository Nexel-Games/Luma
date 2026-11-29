#include "Vulkan/PostProcess/ColorGrade.h"

#include <algorithm>
#include <cmath>

namespace Luma {

Math::Vec3 ApplyColorGrade(const Math::Vec3& linear, const GradeParams& p) {
    if (!p.enabled) return linear;

    Math::Vec3 c = linear;

    // White balance: warm (+temp) lifts red / lowers blue, cool does the reverse.
    const f32 k = 0.1f * p.temperature;
    c.x *= (1.0f + k);
    c.z *= (1.0f - k);

    // Tint: color multiply, blended in by strength.
    c.x = c.x * (1.0f - p.tintStrength) + c.x * p.tint.x * p.tintStrength;
    c.y = c.y * (1.0f - p.tintStrength) + c.y * p.tint.y * p.tintStrength;
    c.z = c.z * (1.0f - p.tintStrength) + c.z * p.tint.z * p.tintStrength;

    // Saturation around Rec.709 luminance.
    const f32 luma = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
    c.x = luma + (c.x - luma) * p.saturation;
    c.y = luma + (c.y - luma) * p.saturation;
    c.z = luma + (c.z - luma) * p.saturation;

    // Contrast around mid-grey 0.5.
    c.x = (c.x - 0.5f) * p.contrast + 0.5f;
    c.y = (c.y - 0.5f) * p.contrast + 0.5f;
    c.z = (c.z - 0.5f) * p.contrast + 0.5f;

    // Gamma (1.0 = neutral).
    if (p.gamma != 1.0f && p.gamma > 0.0f) {
        const f32 inv = 1.0f / p.gamma;
        c.x = std::pow(std::max(c.x, 0.0f), inv);
        c.y = std::pow(std::max(c.y, 0.0f), inv);
        c.z = std::pow(std::max(c.z, 0.0f), inv);
    }
    return c;
}

}  // namespace Luma
