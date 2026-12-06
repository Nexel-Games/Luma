#include "Vulkan/PostProcess/TemporalJitter.h"

namespace Luma {

f32 Halton(u32 index, u32 base) {
    f32 f = 1.0f;
    f32 r = 0.0f;
    u32 i = index;
    while (i > 0) {
        f /= static_cast<f32>(base);
        r += f * static_cast<f32>(i % base);
        i /= base;
    }
    return r;
}

Math::Vec2 JitterOffsetPixels(u64 frameIndex) {
    const u32 idx = static_cast<u32>(frameIndex % 8) + 1;  // 1..8, period 8
    return Math::Vec2{Halton(idx, 2) - 0.5f, Halton(idx, 3) - 0.5f};
}

Math::Mat4 ApplyJitter(const Math::Mat4& proj, Math::Vec2 offsetPixels, u32 width,
                       u32 height) {
    Math::Mat4 out = proj;
    if (width > 0) out.m[8] += 2.0f * offsetPixels.x / static_cast<f32>(width);   // (row0,col2)
    if (height > 0) out.m[9] += 2.0f * offsetPixels.y / static_cast<f32>(height);  // (row1,col2)
    return out;
}

}  // namespace Luma
