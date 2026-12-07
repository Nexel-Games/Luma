#include "Luma/Spline/Spline.h"

#include <algorithm>

namespace Luma::Spline {
namespace {

Math::Vec3 CatmullRom(const Math::Vec3& p0, const Math::Vec3& p1, const Math::Vec3& p2, const Math::Vec3& p3, f32 t) {
    const f32 t2 = t * t, t3 = t2 * t;
    return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
}

}  // namespace

std::vector<Math::Vec3> SplineWorldPoints(const SplineComponent& spline, const Math::Vec3& origin) {
    std::vector<Math::Vec3> out;
    out.reserve(spline.points.size());
    for (const Math::Vec3& p : spline.points) out.push_back(origin + p);
    return out;
}

std::vector<Math::Vec3> SplineTessellate(const std::vector<Math::Vec3>& points, const Math::Vec3& origin,
                                         bool closed, u32 perSegment) {
    const usize n = points.size();
    std::vector<Math::Vec3> out;
    if (n < 2) return out;
    closed = closed && n >= 3;
    perSegment = std::max(perSegment, 1u);
    auto at = [&](i64 i) {
        const i64 count = static_cast<i64>(n);
        const i64 k = closed ? ((i % count) + count) % count : std::clamp<i64>(i, 0, count - 1);
        return origin + points[static_cast<usize>(k)];
    };
    const usize segments = closed ? n : n - 1;
    out.reserve(segments * perSegment + 1);
    for (usize s = 0; s < segments; ++s) {
        const i64 i = static_cast<i64>(s);
        for (u32 k = 0; k < perSegment; ++k)
            out.push_back(CatmullRom(at(i - 1), at(i), at(i + 1), at(i + 2), static_cast<f32>(k) / perSegment));
    }
    if (!closed) out.push_back(at(static_cast<i64>(n) - 1));
    return out;
}

}  // namespace Luma::Spline
