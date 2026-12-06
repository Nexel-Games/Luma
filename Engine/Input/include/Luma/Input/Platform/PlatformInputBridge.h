#pragma once

#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Math/Math.h"

namespace Luma {
class Event;
}

namespace Luma::Input {

class DeviceManager;
class InputEventQueue;
class KeyboardDevice;
class MouseDevice;

// Bridges the existing engine platform/event layer (Luma::Event from the GLFW
// window) into the Gameplay Input System (spec §3, §27 steps 1–3). It owns the
// canonical Keyboard and Mouse devices in the DeviceManager and, for each
// incoming OS event, updates the matching device control and enqueues a
// normalized, timestamped InputEvent. It deliberately does no action
// evaluation or routing: that keeps the platform collection decoupled from the
// runtime update and preserves editor/gameplay separation (spec §47) — the
// editor decides whether to feed an event to this bridge.
class PlatformInputBridge {
public:
    PlatformInputBridge(DeviceManager& devices, InputEventQueue& queue);

    // Translates one engine event at timestamp `now`. Unrecognized events are
    // ignored. Does not mark the engine Event as handled (routing stays with
    // the caller / editor).
    void OnEvent(Luma::Event& event, InputTime now);

    DeviceId KeyboardId() const noexcept { return m_keyboardId; }
    DeviceId MouseId() const noexcept { return m_mouseId; }
    KeyboardDevice* Keyboard() const noexcept { return m_keyboard; }
    MouseDevice* Mouse() const noexcept { return m_mouse; }

private:
    DeviceManager& m_devices;
    InputEventQueue& m_queue;

    KeyboardDevice* m_keyboard = nullptr;
    MouseDevice* m_mouse = nullptr;
    DeviceId m_keyboardId = DeviceId::Invalid;
    DeviceId m_mouseId = DeviceId::Invalid;

    Math::Vec2 m_lastPointer{0.0f, 0.0f};
    bool m_havePointer = false;
};

}  // namespace Luma::Input
