#include "Vulkan/PostProcess/TaaResolve.h"

namespace Luma {

namespace {
f32 Clamp(f32 v, f32 lo, f32 hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace

Math::Vec3 ClipHistoryToNeighborhood(const Math::Vec3& history, const Math::Vec3& lo,
                                     const Math::Vec3& hi) {
    return Math::Vec3{Clamp(history.x, lo.x, hi.x), Clamp(history.y, lo.y, hi.y),
                      Clamp(history.z, lo.z, hi.z)};
}

Math::Vec3 ResolveTaaColor(const Math::Vec3& current, const Math::Vec3& history,
                           const Math::Vec3& lo, const Math::Vec3& hi, f32 historyWeight) {
    const Math::Vec3 h = ClipHistoryToNeighborhood(history, lo, hi);
    const f32 w = Clamp(historyWeight, 0.0f, 1.0f);
    return Math::Vec3{current.x * (1.0f - w) + h.x * w, current.y * (1.0f - w) + h.y * w,
                      current.z * (1.0f - w) + h.z * w};
}

}  // namespace Luma
