#include "Luma/Input/Devices/InputDevice.h"

namespace Luma::Input {

InputDevice::InputDevice(DeviceType type, std::string displayName)
    : m_type(type), m_displayName(std::move(displayName)) {}

u32 InputDevice::AddControl(std::string name, std::string displayName,
                            ControlType type, std::string category) {
    const u32 index = static_cast<u32>(m_controls.size());
    InputControl control;
    control.name = std::move(name);
    control.displayName = std::move(displayName);
    control.type = type;
    control.index = index;
    control.category = std::move(category);
    m_controls.push_back(std::move(control));

    // Seed state with the control's natural zero value.
    const InputValueType vt = NaturalValueType(type);
    InputValue zero;
    switch (vt) {
        case InputValueType::Bool: zero = InputValue::Bool(false); break;
        case InputValueType::Float: zero = InputValue::Float(0.0f); break;
        case InputValueType::Vector2: zero = InputValue::Vec2({0.0f, 0.0f}); break;
        case InputValueType::Vector3:
            zero = InputValue::Vec3({0.0f, 0.0f, 0.0f});
            break;
        default: break;
    }
    m_current.push_back(zero);
    m_previous.push_back(zero);
    m_changeTime.push_back(0.0);
    return index;
}

i32 InputDevice::FindControl(std::string_view name) const noexcept {
    for (const InputControl& c : m_controls)
        if (c.name == name) return static_cast<i32>(c.index);
    return -1;
}

const InputControl* InputDevice::ControlAt(u32 index) const noexcept {
    return index < m_controls.size() ? &m_controls[index] : nullptr;
}

InputValue InputDevice::Read(u32 index) const noexcept {
    return index < m_current.size() ? m_current[index] : InputValue{};
}

InputValue InputDevice::ReadPrevious(u32 index) const noexcept {
    return index < m_previous.size() ? m_previous[index] : InputValue{};
}

InputTime InputDevice::LastChangeTime(u32 index) const noexcept {
    return index < m_changeTime.size() ? m_changeTime[index] : 0.0;
}

void InputDevice::Write(u32 index, InputValue value, InputTime time) noexcept {
    if (index >= m_current.size()) return;
    if (m_current[index] != value) {
        m_current[index] = value;
        m_changeTime[index] = time;
    }
}

bool InputDevice::Write(std::string_view name, InputValue value,
                        InputTime time) noexcept {
    const i32 index = FindControl(name);
    if (index < 0) return false;
    Write(static_cast<u32>(index), value, time);
    return true;
}

void InputDevice::BeginFrame() noexcept {
    m_previous = m_current;
}

void InputDevice::ResetState(InputTime time) noexcept {
    for (usize i = 0; i < m_controls.size(); ++i) {
        const InputValueType vt = NaturalValueType(m_controls[i].type);
        InputValue zero;
        switch (vt) {
            case InputValueType::Bool: zero = InputValue::Bool(false); break;
            case InputValueType::Float: zero = InputValue::Float(0.0f); break;
            case InputValueType::Vector2:
                zero = InputValue::Vec2({0.0f, 0.0f});
                break;
            case InputValueType::Vector3:
                zero = InputValue::Vec3({0.0f, 0.0f, 0.0f});
                break;
            default: break;
        }
        if (m_current[i] != zero) {
            m_current[i] = zero;
            m_changeTime[i] = time;
        }
    }
}

}  // namespace Luma::Input
