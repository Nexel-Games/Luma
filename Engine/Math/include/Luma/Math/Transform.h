#pragma once

#include <algorithm>
#include <cmath>

#include "Luma/Math/Quat.h"

namespace Luma::Math {

// TransformComponent composes rotations as Ry * Rx * Rz; use the matching
// extraction order when a quaternion is shown or edited through Euler fields.
inline Vec3 EulerYXZDegrees(const Quat& rotation) {
    const Mat4 matrix = rotation.ToMat4();
    const f32 x = std::asin(std::clamp(-matrix.m[9], -1.0f, 1.0f));
    const f32 cosX = std::cos(x);
    f32 y = 0.0f;
    f32 z = 0.0f;
    if (std::fabs(cosX) > 1.0e-5f) {
        y = std::atan2(matrix.m[8], matrix.m[10]);
        z = std::atan2(matrix.m[1], matrix.m[5]);
    } else {
        y = std::atan2(x > 0.0f ? matrix.m[4] : -matrix.m[4], matrix.m[0]);
    }
    constexpr f32 kDegreesPerRadian = 180.0f / kPi;
    return {x * kDegreesPerRadian, y * kDegreesPerRadian, z * kDegreesPerRadian};
}

inline Mat4 ComposeTRS(const Vec3& translation, const Quat& rotation, const Vec3& scale) {
    return Translate(translation) * rotation.ToMat4() * Scale(scale);
}

inline bool DecomposeTRS(const Mat4& matrix, Vec3& translation, Quat& rotation, Vec3& scale) {
    translation = {matrix.m[12], matrix.m[13], matrix.m[14]};
    scale = {std::sqrt(matrix.m[0] * matrix.m[0] + matrix.m[1] * matrix.m[1] +
                       matrix.m[2] * matrix.m[2]),
             std::sqrt(matrix.m[4] * matrix.m[4] + matrix.m[5] * matrix.m[5] +
                       matrix.m[6] * matrix.m[6]),
             std::sqrt(matrix.m[8] * matrix.m[8] + matrix.m[9] * matrix.m[9] +
                       matrix.m[10] * matrix.m[10])};
    if (!std::isfinite(scale.x) || !std::isfinite(scale.y) || !std::isfinite(scale.z) ||
        scale.x <= 1.0e-8f || scale.y <= 1.0e-8f || scale.z <= 1.0e-8f) {
        return false;
    }

    const f32 determinant =
        matrix.m[0] * (matrix.m[5] * matrix.m[10] - matrix.m[9] * matrix.m[6]) -
        matrix.m[4] * (matrix.m[1] * matrix.m[10] - matrix.m[9] * matrix.m[2]) +
        matrix.m[8] * (matrix.m[1] * matrix.m[6] - matrix.m[5] * matrix.m[2]);
    if (!std::isfinite(determinant)) {
        return false;
    }
    if (determinant < 0.0f) {
        scale.x = -scale.x;
    }

    const f32 m00 = matrix.m[0] / scale.x;
    const f32 m10 = matrix.m[1] / scale.x;
    const f32 m20 = matrix.m[2] / scale.x;
    const f32 m01 = matrix.m[4] / scale.y;
    const f32 m11 = matrix.m[5] / scale.y;
    const f32 m21 = matrix.m[6] / scale.y;
    const f32 m02 = matrix.m[8] / scale.z;
    const f32 m12 = matrix.m[9] / scale.z;
    const f32 m22 = matrix.m[10] / scale.z;
    const f32 trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        const f32 s = std::sqrt(trace + 1.0f) * 2.0f;
        if (s <= 1.0e-8f) return false;
        rotation = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
    } else if (m00 > m11 && m00 > m22) {
        const f32 s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        if (s <= 1.0e-8f) return false;
        rotation = {0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    } else if (m11 > m22) {
        const f32 s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        if (s <= 1.0e-8f) return false;
        rotation = {(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
    } else {
        const f32 s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        if (s <= 1.0e-8f) return false;
        rotation = {(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
    }
    rotation = Normalize(rotation);
    return std::isfinite(translation.x) && std::isfinite(translation.y) &&
           std::isfinite(translation.z) && std::isfinite(rotation.x) &&
           std::isfinite(rotation.y) && std::isfinite(rotation.z) &&
           std::isfinite(rotation.w);
}

}  // namespace Luma::Math
