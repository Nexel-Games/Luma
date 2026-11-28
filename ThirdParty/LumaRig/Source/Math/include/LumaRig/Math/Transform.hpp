// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Math/MathTypes.hpp"

namespace lrb::math
{

/// Engine-independent TRS transform using quaternion rotation.
struct Transform
{
    Vec3 position{0.0f, 0.0f, 0.0f};
    Quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; // (w, x, y, z)
    Vec3 scale{1.0f, 1.0f, 1.0f};

    [[nodiscard]] static Transform Identity() noexcept
    {
        return Transform{};
    }

    [[nodiscard]] Mat4 ToMatrix() const noexcept
    {
        Mat4 t = glm::translate(Mat4(1.0f), position);
        Mat4 r = glm::mat4_cast(glm::normalize(rotation));
        Mat4 s = glm::scale(Mat4(1.0f), scale);
        return t * r * s;
    }

    [[nodiscard]] Vec3 TransformPoint(const Vec3& point) const noexcept
    {
        const Vec4 res = ToMatrix() * Vec4(point, 1.0f);
        return Vec3(res);
    }

    [[nodiscard]] Vec3 TransformDirection(const Vec3& dir) const noexcept
    {
        return glm::normalize(rotation) * dir;
    }
};

} // namespace lrb::math
