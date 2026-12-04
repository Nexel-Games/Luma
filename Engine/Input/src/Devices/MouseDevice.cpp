#include "Luma/Input/Devices/MouseDevice.h"

namespace Luma::Input {

MouseDevice::MouseDevice() : InputDevice(DeviceType::Mouse, "Mouse") {
    m_left = AddControl("leftButton", "Left Button", ControlType::Button, "Buttons");
    m_right = AddControl("rightButton", "Right Button", ControlType::Button, "Buttons");
    m_middle = AddControl("middleButton", "Middle Button", ControlType::Button, "Buttons");
    m_button4 = AddControl("forwardButton", "Button 4", ControlType::Button, "Buttons");
    m_button5 = AddControl("backButton", "Button 5", ControlType::Button, "Buttons");
    m_position = AddControl("position", "Position", ControlType::PointerPosition, "Position");
    m_delta = AddControl("delta", "Delta", ControlType::Delta, "Delta");
    m_scroll = AddControl("scroll", "Scroll", ControlType::Scroll, "Scroll");

    DeviceCapabilities caps;
    caps.isPointer = true;
    SetCapabilities(caps);
}

i32 MouseDevice::ControlForButton(MouseButton button) const noexcept {
    switch (button) {
        case MouseButton::Left: return static_cast<i32>(m_left);
        case MouseButton::Right: return static_cast<i32>(m_right);
        case MouseButton::Middle: return static_cast<i32>(m_middle);
        case MouseButton::Button4: return static_cast<i32>(m_button4);
        case MouseButton::Button5: return static_cast<i32>(m_button5);
    }
    return -1;
}

bool MouseDevice::SetButton(MouseButton button, bool pressed, InputTime time) {
    const i32 index = ControlForButton(button);
    if (index < 0) return false;
    Write(static_cast<u32>(index), InputValue::Bool(pressed), time);
    return true;
}

void MouseDevice::SetPosition(Math::Vec2 position, InputTime time) {
    Write(m_position, InputValue::Vec2(position), time);
}

void MouseDevice::AddDelta(Math::Vec2 delta, InputTime time) {
    const Math::Vec2 current = Read(m_delta).ReadVector2();
    Write(m_delta, InputValue::Vec2(current + delta), time);
}

void MouseDevice::AddScroll(Math::Vec2 scroll, InputTime time) {
    const Math::Vec2 current = Read(m_scroll).ReadVector2();
    Write(m_scroll, InputValue::Vec2(current + scroll), time);
}

void MouseDevice::BeginFrame() noexcept {
    InputDevice::BeginFrame();
    // Delta and scroll describe only the elapsed update; clear them so the next
    // frame accumulates fresh movement. Position is absolute and persists.
    Write(m_delta, InputValue::Vec2({0.0f, 0.0f}), LastChangeTime(m_delta));
    Write(m_scroll, InputValue::Vec2({0.0f, 0.0f}), LastChangeTime(m_scroll));
}

}  // namespace Luma::Input
