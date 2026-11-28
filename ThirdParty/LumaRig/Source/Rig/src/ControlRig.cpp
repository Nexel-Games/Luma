// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Rig/RigTypes.hpp"

namespace lrb::rig
{

const char* ToString(ControlShape shape) noexcept
{
    switch (shape)
    {
    case ControlShape::Circle:  return "Circle";
    case ControlShape::Box:     return "Box";
    case ControlShape::Sphere:  return "Sphere";
    case ControlShape::Diamond: return "Diamond";
    case ControlShape::Arrow:   return "Arrow";
    case ControlShape::Locator: return "Locator";
    }
    return "Circle";
}

void ControlRig::Clear()
{
    m_controls.clear();
    m_nextId = 1;
}

ControlId ControlRig::AddControl(RigControl control)
{
    control.id = m_nextId++;
    m_controls.push_back(std::move(control));
    return m_controls.back().id;
}

const RigControl* ControlRig::FindControl(ControlId id) const noexcept
{
    if (id == kInvalidControlId) return nullptr;
    for (const auto& c : m_controls)
    {
        if (c.id == id) return &c;
    }
    return nullptr;
}

RigControl* ControlRig::FindControlMutable(ControlId id) noexcept
{
    if (id == kInvalidControlId) return nullptr;
    for (auto& c : m_controls)
    {
        if (c.id == id) return &c;
    }
    return nullptr;
}

const RigControl* ControlRig::FindControlByName(const std::string& name) const noexcept
{
    for (const auto& c : m_controls)
    {
        if (c.name == name) return &c;
    }
    return nullptr;
}

const RigControl* ControlRig::FindControlBySlot(const std::string& slotKey) const noexcept
{
    if (slotKey.empty()) return nullptr;
    for (const auto& c : m_controls)
    {
        if (c.slotKey == slotKey) return &c;
    }
    return nullptr;
}

void ControlRig::ResetAllControls()
{
    for (auto& c : m_controls)
    {
        c.localOffsetTransform = math::Transform::Identity();
    }
}

} // namespace lrb::rig
