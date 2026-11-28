// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Math/MathTypes.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <cstdint>
#include <string>

namespace lrb::constraints
{

using ConstraintId = std::uint64_t;
inline constexpr ConstraintId kInvalidConstraintId = 0;

enum class ConstraintType
{
    Parent = 0,
    Position,
    Rotation,
    Scale,
    Aim,
    LookAt,
    Distance,
    TransformCopy,
    JointLimit
};

[[nodiscard]] inline const char* ToString(ConstraintType type) noexcept
{
    switch (type)
    {
    case ConstraintType::Parent:        return "Parent";
    case ConstraintType::Position:      return "Position";
    case ConstraintType::Rotation:      return "Rotation";
    case ConstraintType::Scale:         return "Scale";
    case ConstraintType::Aim:           return "Aim";
    case ConstraintType::LookAt:        return "LookAt";
    case ConstraintType::Distance:      return "Distance";
    case ConstraintType::TransformCopy: return "Transform Copy";
    case ConstraintType::JointLimit:    return "Joint Limit";
    }
    return "Parent";
}

enum class ConstraintSpace
{
    World = 0,
    Local
};

struct RigConstraint
{
    ConstraintId id = kInvalidConstraintId;
    std::string name{"Constraint"};
    ConstraintType type = ConstraintType::Parent;
    ConstraintSpace space = ConstraintSpace::World;

    skeleton::BoneId sourceBoneId = skeleton::kInvalidBoneId;
    skeleton::BoneId targetBoneId = skeleton::kInvalidBoneId; // Driven bone

    bool enabled = true;
    float weight = 1.0f;
    int priority = 0;

    math::Vec3 positionOffset{0.0f};
    math::Quat rotationOffset{1.0f, 0.0f, 0.0f, 0.0f};
    math::Vec3 aimAxis{0.0f, 0.0f, 1.0f};
    math::Vec3 upAxis{0.0f, 1.0f, 0.0f};
    float targetDistance = 1.0f;
};

} // namespace lrb::constraints
