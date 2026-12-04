#include "Luma/Input/Core/InputValue.h"

#include <cmath>

namespace Luma::Input {

const char* ToString(InputValueType type) noexcept {
    switch (type) {
        case InputValueType::None: return "None";
        case InputValueType::Bool: return "Bool";
        case InputValueType::Float: return "Float";
        case InputValueType::Vector2: return "Vector2";
        case InputValueType::Vector3: return "Vector3";
        case InputValueType::Count: break;
    }
    return "None";
}

InputValueType NaturalValueType(ControlType control) noexcept {
    switch (control) {
        case ControlType::Button:
        case ControlType::Key: return InputValueType::Bool;
        case ControlType::Axis1D:
        case ControlType::Analog: return InputValueType::Float;
        case ControlType::Stick:
        case ControlType::Vector2:
        case ControlType::PointerPosition:
        case ControlType::Delta:
        case ControlType::Scroll:
        case ControlType::DPad: return InputValueType::Vector2;
        case ControlType::Vector3: return InputValueType::Vector3;
        case ControlType::Count: break;
    }
    return InputValueType::None;
}

u32 ComponentCount(InputValueType type) noexcept {
    switch (type) {
        case InputValueType::Bool:
        case InputValueType::Float: return 1;
        case InputValueType::Vector2: return 2;
        case InputValueType::Vector3: return 3;
        case InputValueType::None:
        case InputValueType::Count: break;
    }
    return 0;
}

bool InputValue::ReadBool(f32 pressPoint) const noexcept {
    switch (m_type) {
        case InputValueType::Bool: return m_x != 0.0f;
        case InputValueType::Float: return std::fabs(m_x) >= pressPoint;
        case InputValueType::Vector2:
        case InputValueType::Vector3: return Magnitude() >= pressPoint;
        default: return false;
    }
}

f32 InputValue::ReadFloat() const noexcept {
    switch (m_type) {
        case InputValueType::Bool:
        case InputValueType::Float: return m_x;
        case InputValueType::Vector2:
        case InputValueType::Vector3: return Magnitude();
        default: return 0.0f;
    }
}

f32 InputValue::Magnitude() const noexcept {
    switch (m_type) {
        case InputValueType::Bool:
        case InputValueType::Float: return std::fabs(m_x);
        case InputValueType::Vector2: return std::sqrt(m_x * m_x + m_y * m_y);
        case InputValueType::Vector3:
            return std::sqrt(m_x * m_x + m_y * m_y + m_z * m_z);
        default: return 0.0f;
    }
}

bool InputValue::IsZero() const noexcept {
    const u32 n = ComponentCount(m_type);
    if (n >= 1 && m_x != 0.0f) return false;
    if (n >= 2 && m_y != 0.0f) return false;
    if (n >= 3 && m_z != 0.0f) return false;
    return true;
}

}  // namespace Luma::Input
