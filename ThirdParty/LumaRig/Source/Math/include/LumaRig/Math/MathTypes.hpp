// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>

namespace lrb::math
{

using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using Mat3 = glm::mat3;
using Mat4 = glm::mat4;
using Quat = glm::quat;

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kEpsilon = 1e-6f;

[[nodiscard]] constexpr float DegreesToRadians(float degrees) noexcept
{
    return degrees * (kPi / 180.0f);
}

[[nodiscard]] constexpr float RadiansToDegrees(float radians) noexcept
{
    return radians * (180.0f / kPi);
}

template <typename T>
[[nodiscard]] constexpr T Clamp(T value, T minVal, T maxVal) noexcept
{
    return std::max(minVal, std::min(value, maxVal));
}

[[nodiscard]] inline bool NearlyEqual(float a, float b, float eps = kEpsilon) noexcept
{
    return std::abs(a - b) <= eps;
}

} // namespace lrb::math
