#pragma once

#include "Luma/API/Types.h"
#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// Math API — a consistent public surface over the engine's existing math
// (Luma::Math). No competing implementation: these forward to the engine's
// vectors/matrices so future Lua and XGraph nodes compute identically. Invalid
// numeric inputs are handled safely (e.g. normalizing a zero vector returns it
// unchanged, as the engine does).

namespace Luma::API::MathApi {

// Scalars.
f32 Clampf(f32 v, f32 lo, f32 hi);
f32 Lerpf(f32 a, f32 b, f32 t);
f32 DegreesToRadians(f32 degrees);
f32 RadiansToDegrees(f32 radians);

// Vectors.
f32 Dot(Math::Vec3 a, Math::Vec3 b);
Math::Vec3 Cross(Math::Vec3 a, Math::Vec3 b);
Math::Vec3 Normalize(Math::Vec3 v);
f32 Length(Math::Vec3 v);
f32 Distance(Math::Vec3 a, Math::Vec3 b);
Math::Vec3 Lerp(Math::Vec3 a, Math::Vec3 b, f32 t);

// Matrices / transforms.
Math::Mat4 Multiply(const Math::Mat4& a, const Math::Mat4& b);
Math::Mat4 Inverse(const Math::Mat4& m);
Math::Mat4 ComposeTransform(const TransformValue& t);
// Rotate a vector by an Euler rotation (degrees), engine rotation order.
Math::Vec3 RotateVector(Math::Vec3 v, Math::Vec3 eulerDegrees);

}  // namespace Luma::API::MathApi
