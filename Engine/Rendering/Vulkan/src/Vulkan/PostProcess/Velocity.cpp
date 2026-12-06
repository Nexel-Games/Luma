#include "Vulkan/PostProcess/Velocity.h"

namespace Luma {

namespace {
// Project a world point to UV [0,1] with a column-major view-proj (m[c*4+r]).
Math::Vec2 ProjectToUV(const Math::Mat4& vp, const Math::Vec4& p) {
    const float* m = vp.m;
    const f32 cx = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12] * p.w;
    const f32 cy = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13] * p.w;
    const f32 cw = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15] * p.w;
    const f32 invW = (cw != 0.0f) ? 1.0f / cw : 0.0f;
    const f32 ndcX = cx * invW;
    const f32 ndcY = cy * invW;
    return Math::Vec2{ndcX * 0.5f + 0.5f, ndcY * 0.5f + 0.5f};
}
}  // namespace

Math::Vec2 ScreenVelocity(const Math::Vec4& worldPos,
                          const Math::Mat4& curViewProjNoJitter,
                          const Math::Mat4& prevViewProjNoJitter) {
    const Math::Vec2 cur = ProjectToUV(curViewProjNoJitter, worldPos);
    const Math::Vec2 prev = ProjectToUV(prevViewProjNoJitter, worldPos);
    return Math::Vec2{prev.x - cur.x, prev.y - cur.y};
}

}  // namespace Luma
