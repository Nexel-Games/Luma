#pragma once

#include "Luma/Input/Devices/InputDevice.h"
#include "Luma/Input/Devices/KeyCodes.h"
#include "Luma/Math/Math.h"

// Standard gamepad device. Exposes face/shoulder/system buttons, a directional
// pad, two analog sticks (Vector2) and two analog triggers (0..1). The layout
// is layout-agnostic (spec §5: do not assume identical physical layouts); a
// concrete backend maps its raw axes/buttons onto these controls. No haptic
// capability is claimed here because the current GLFW backend exposes no rumble
// output (spec §46 — honest capability reporting).

namespace Luma::Input {

class GamepadDevice final : public InputDevice {
public:
    explicit GamepadDevice(std::string displayName = "Gamepad");

    bool SetButton(GamepadButton button, bool pressed, InputTime time);
    // Normalized stick vector (components in -1..1). Processors apply dead zones.
    void SetStick(GamepadAxis stick, Math::Vec2 value, InputTime time);
    // Analog trigger value (0..1).
    void SetTrigger(GamepadAxis trigger, f32 value, InputTime time);

    i32 ControlForButton(GamepadButton button) const noexcept;
    u32 LeftStickControl() const noexcept { return m_leftStick; }
    u32 RightStickControl() const noexcept { return m_rightStick; }
    u32 LeftTriggerControl() const noexcept { return m_leftTrigger; }
    u32 RightTriggerControl() const noexcept { return m_rightTrigger; }

private:
    u32 m_buttons[static_cast<usize>(GamepadButton::Count)] = {};
    u32 m_leftStick = 0, m_rightStick = 0, m_leftTrigger = 0, m_rightTrigger = 0;
};

}  // namespace Luma::Input
