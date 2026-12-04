#include "Luma/API/MathApi.h"

#include <cmath>

namespace Luma::API::MathApi {

f32 Clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : (v > hi ? hi : v); }
f32 Lerpf(f32 a, f32 b, f32 t) { return a + (b - a) * t; }
f32 DegreesToRadians(f32 degrees) { return Math::Radians(degrees); }
f32 RadiansToDegrees(f32 radians) { return radians * (180.0f / Math::kPi); }

f32 Dot(Math::Vec3 a, Math::Vec3 b) { return Math::Dot(a, b); }
Math::Vec3 Cross(Math::Vec3 a, Math::Vec3 b) { return Math::Cross(a, b); }
Math::Vec3 Normalize(Math::Vec3 v) { return Math::Normalize(v); }
f32 Length(Math::Vec3 v) { return std::sqrt(Math::Dot(v, v)); }
f32 Distance(Math::Vec3 a, Math::Vec3 b) {
    const Math::Vec3 d = a - b;
    return std::sqrt(Math::Dot(d, d));
}
Math::Vec3 Lerp(Math::Vec3 a, Math::Vec3 b, f32 t) { return a + (b - a) * t; }

Math::Mat4 Multiply(const Math::Mat4& a, const Math::Mat4& b) { return a * b; }
Math::Mat4 Inverse(const Math::Mat4& m) { return Math::Inverse(m); }
Math::Mat4 ComposeTransform(const TransformValue& t) { return t.Matrix(); }

Math::Vec3 RotateVector(Math::Vec3 v, Math::Vec3 eulerDegrees) {
    using namespace Math;
    const Mat4 r = RotateY(Radians(eulerDegrees.y)) * RotateX(Radians(eulerDegrees.x)) *
                   RotateZ(Radians(eulerDegrees.z));
    return Vec3{r.m[0] * v.x + r.m[4] * v.y + r.m[8] * v.z,
                r.m[1] * v.x + r.m[5] * v.y + r.m[9] * v.z,
                r.m[2] * v.x + r.m[6] * v.y + r.m[10] * v.z};
}

}  // namespace Luma::API::MathApi
