// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/BoneMapping/BoneMappingTypes.hpp"
#include "LumaRig/Math/MathTypes.hpp"
#include "LumaRig/Math/Transform.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace lrb::rig
{

using ControlId = std::uint64_t;
inline constexpr ControlId kInvalidControlId = 0;

enum class ControlShape
{
    Circle = 0,
    Box,
    Sphere,
    Diamond,
    Arrow,
    Locator
};

[[nodiscard]] const char* ToString(ControlShape shape) noexcept;

struct RigControl
{
    ControlId id = kInvalidControlId;
    ControlId parentId = kInvalidControlId;

    std::string name;
    std::string slotKey;
    std::string category;
    skeleton::BoneId drivenBoneId = skeleton::kInvalidBoneId;

    ControlShape shape = ControlShape::Circle;
    math::Vec3 color{0.96f, 0.55f, 0.14f};
    float size = 0.15f;
    bool visible = true;

    math::Transform restTransform;
    math::Transform localOffsetTransform;

    [[nodiscard]] math::Mat4 GetWorldMatrix() const noexcept
    {
        return restTransform.ToMatrix() * localOffsetTransform.ToMatrix();
    }
};

/// Data-driven control rig generated non-destructively from a skeleton and bone mapping.
class ControlRig
{
public:
    ControlRig() = default;

    void Clear();

    void SetName(std::string name) { m_name = std::move(name); }
    [[nodiscard]] const std::string& GetName() const noexcept { return m_name; }

    void SetTemplateType(bonemapping::RigTemplateType type) noexcept { m_templateType = type; }
    [[nodiscard]] bonemapping::RigTemplateType GetTemplateType() const noexcept { return m_templateType; }

    ControlId AddControl(RigControl control);

    [[nodiscard]] bool IsEmpty() const noexcept { return m_controls.empty(); }
    [[nodiscard]] std::size_t GetControlCount() const noexcept { return m_controls.size(); }
    [[nodiscard]] const std::vector<RigControl>& GetControls() const noexcept { return m_controls; }
    [[nodiscard]] std::vector<RigControl>& GetControlsMutable() noexcept { return m_controls; }

    [[nodiscard]] const RigControl* FindControl(ControlId id) const noexcept;
    [[nodiscard]] RigControl* FindControlMutable(ControlId id) noexcept;
    [[nodiscard]] const RigControl* FindControlByName(const std::string& name) const noexcept;
    [[nodiscard]] const RigControl* FindControlBySlot(const std::string& slotKey) const noexcept;

    void ResetAllControls();

private:
    std::string m_name{"ControlRig"};
    bonemapping::RigTemplateType m_templateType = bonemapping::RigTemplateType::Humanoid;
    std::vector<RigControl> m_controls;
    ControlId m_nextId = 1;
};

} // namespace lrb::rig
