#include "Luma/Input/Devices/GamepadDevice.h"

namespace Luma::Input {

namespace {
struct ButtonDef {
    GamepadButton button;
    const char* token;
    const char* display;
    const char* category;
};
constexpr ButtonDef kButtons[] = {
    {GamepadButton::South, "buttonSouth", "A / Cross", "Face Buttons"},
    {GamepadButton::East, "buttonEast", "B / Circle", "Face Buttons"},
    {GamepadButton::West, "buttonWest", "X / Square", "Face Buttons"},
    {GamepadButton::North, "buttonNorth", "Y / Triangle", "Face Buttons"},
    {GamepadButton::LeftShoulder, "leftShoulder", "Left Bumper", "Shoulder Buttons"},
    {GamepadButton::RightShoulder, "rightShoulder", "Right Bumper", "Shoulder Buttons"},
    {GamepadButton::Select, "select", "Select / Back", "System"},
    {GamepadButton::Start, "start", "Start / Menu", "System"},
    {GamepadButton::LeftStickPress, "leftStickPress", "Left Stick Press", "Sticks"},
    {GamepadButton::RightStickPress, "rightStickPress", "Right Stick Press", "Sticks"},
    {GamepadButton::DPadUp, "dpad/up", "D-Pad Up", "D-Pad"},
    {GamepadButton::DPadRight, "dpad/right", "D-Pad Right", "D-Pad"},
    {GamepadButton::DPadDown, "dpad/down", "D-Pad Down", "D-Pad"},
    {GamepadButton::DPadLeft, "dpad/left", "D-Pad Left", "D-Pad"},
};
}  // namespace

GamepadDevice::GamepadDevice(std::string displayName)
    : InputDevice(DeviceType::Gamepad, std::move(displayName)) {
    for (const ButtonDef& b : kButtons) {
        const u32 index =
            AddControl(b.token, b.display, ControlType::Button, b.category);
        m_buttons[static_cast<usize>(b.button)] = index;
    }
    m_leftStick = AddControl("leftStick", "Left Stick", ControlType::Stick, "Left Stick");
    m_rightStick = AddControl("rightStick", "Right Stick", ControlType::Stick, "Right Stick");
    m_leftTrigger = AddControl("leftTrigger", "Left Trigger", ControlType::Analog, "Triggers");
    m_rightTrigger = AddControl("rightTrigger", "Right Trigger", ControlType::Analog, "Triggers");
    // No DeviceCapabilities::hasHaptics: the GLFW backend exposes no rumble.
}

i32 GamepadDevice::ControlForButton(GamepadButton button) const noexcept {
    if (button >= GamepadButton::Count) return -1;
    return static_cast<i32>(m_buttons[static_cast<usize>(button)]);
}

bool GamepadDevice::SetButton(GamepadButton button, bool pressed, InputTime time) {
    const i32 index = ControlForButton(button);
    if (index < 0) return false;
    Write(static_cast<u32>(index), InputValue::Bool(pressed), time);
    return true;
}

void GamepadDevice::SetStick(GamepadAxis stick, Math::Vec2 value, InputTime time) {
    const u32 index = (stick == GamepadAxis::RightStick) ? m_rightStick : m_leftStick;
    Write(index, InputValue::Vec2(value), time);
}

void GamepadDevice::SetTrigger(GamepadAxis trigger, f32 value, InputTime time) {
    const u32 index =
        (trigger == GamepadAxis::RightTrigger) ? m_rightTrigger : m_leftTrigger;
    Write(index, InputValue::Float(value), time);
}

}  // namespace Luma::Input
