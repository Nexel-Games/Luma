#include "Luma/Input/Platform/PlatformInputBridge.h"

#include <memory>

#include "Luma/Core/Event.h"
#include "Luma/Core/Events.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Devices/KeyboardDevice.h"
#include "Luma/Input/Devices/MouseDevice.h"
#include "Luma/Input/Events/InputEventQueue.h"

namespace Luma::Input {

namespace {
// GLFW mouse button numbers match MouseButton's values (0=left,1=right,2=mid).
MouseButton ToMouseButton(i32 glfwButton) {
    return static_cast<MouseButton>(glfwButton);
}
}  // namespace

PlatformInputBridge::PlatformInputBridge(DeviceManager& devices,
                                         InputEventQueue& queue)
    : m_devices(devices), m_queue(queue) {
    auto keyboard = std::make_unique<KeyboardDevice>();
    auto mouse = std::make_unique<MouseDevice>();
    m_keyboard = keyboard.get();
    m_mouse = mouse.get();
    m_keyboardId = m_devices.Register(std::move(keyboard));
    m_mouseId = m_devices.Register(std::move(mouse));
}

void PlatformInputBridge::OnEvent(Luma::Event& event, InputTime now) {
    EventDispatcher dispatcher(event);

    dispatcher.Dispatch<KeyPressedEvent>([&](KeyPressedEvent& e) {
        // Key repeats are a platform artifact; the Repeat interaction derives
        // its own timing, so only real transitions update device state.
        if (e.IsRepeat()) return false;
        const auto key = static_cast<Key>(e.Keycode());
        if (!m_keyboard->SetKey(key, true, now)) return false;
        const i32 control = m_keyboard->ControlForKey(key);
        m_queue.Push({InputEventType::ButtonPressed, m_keyboardId,
                      static_cast<u32>(control), InputValue::Bool(true), now});
        return false;
    });

    dispatcher.Dispatch<KeyReleasedEvent>([&](KeyReleasedEvent& e) {
        const auto key = static_cast<Key>(e.Keycode());
        if (!m_keyboard->SetKey(key, false, now)) return false;
        const i32 control = m_keyboard->ControlForKey(key);
        m_queue.Push({InputEventType::ButtonReleased, m_keyboardId,
                      static_cast<u32>(control), InputValue::Bool(false), now});
        return false;
    });

    dispatcher.Dispatch<MouseButtonPressedEvent>([&](MouseButtonPressedEvent& e) {
        const MouseButton button = ToMouseButton(e.Button());
        if (!m_mouse->SetButton(button, true, now)) return false;
        const i32 control = m_mouse->FindControl(
            button == MouseButton::Left     ? "leftButton"
            : button == MouseButton::Right  ? "rightButton"
            : button == MouseButton::Middle ? "middleButton"
            : button == MouseButton::Button4 ? "forwardButton"
                                             : "backButton");
        m_queue.Push({InputEventType::ButtonPressed, m_mouseId,
                      static_cast<u32>(control < 0 ? 0 : control),
                      InputValue::Bool(true), now});
        return false;
    });

    dispatcher.Dispatch<MouseButtonReleasedEvent>([&](MouseButtonReleasedEvent& e) {
        const MouseButton button = ToMouseButton(e.Button());
        if (!m_mouse->SetButton(button, false, now)) return false;
        const i32 control = m_mouse->FindControl(
            button == MouseButton::Left     ? "leftButton"
            : button == MouseButton::Right  ? "rightButton"
            : button == MouseButton::Middle ? "middleButton"
            : button == MouseButton::Button4 ? "forwardButton"
                                             : "backButton");
        m_queue.Push({InputEventType::ButtonReleased, m_mouseId,
                      static_cast<u32>(control < 0 ? 0 : control),
                      InputValue::Bool(false), now});
        return false;
    });

    dispatcher.Dispatch<MouseMovedEvent>([&](MouseMovedEvent& e) {
        const Math::Vec2 pos{e.X(), e.Y()};
        m_mouse->SetPosition(pos, now);
        m_queue.Push({InputEventType::PointerMoved, m_mouseId,
                      m_mouse->PositionControl(), InputValue::Vec2(pos), now});
        // Derive relative movement; the first sample establishes the origin and
        // produces no spurious delta.
        if (m_havePointer) {
            const Math::Vec2 delta = pos - m_lastPointer;
            m_mouse->AddDelta(delta, now);
            m_queue.Push({InputEventType::PointerDelta, m_mouseId,
                          m_mouse->DeltaControl(), InputValue::Vec2(delta), now});
        }
        m_lastPointer = pos;
        m_havePointer = true;
        return false;
    });

    dispatcher.Dispatch<MouseScrolledEvent>([&](MouseScrolledEvent& e) {
        const Math::Vec2 scroll{e.OffsetX(), e.OffsetY()};
        m_mouse->AddScroll(scroll, now);
        m_queue.Push({InputEventType::Scroll, m_mouseId, m_mouse->ScrollControl(),
                      InputValue::Vec2(scroll), now});
        return false;
    });

    dispatcher.Dispatch<WindowLostFocusEvent>([&](WindowLostFocusEvent&) {
        // Release all held controls so nothing stays stuck while unfocused
        // (spec §47 focus policy; refined in Milestone F).
        m_keyboard->ResetState(now);
        m_mouse->ResetState(now);
        m_havePointer = false;
        m_queue.Push({InputEventType::FocusLost, DeviceId::Invalid, 0,
                      InputValue{}, now});
        return false;
    });

    dispatcher.Dispatch<WindowFocusEvent>([&](WindowFocusEvent&) {
        m_queue.Push({InputEventType::FocusGained, DeviceId::Invalid, 0,
                      InputValue{}, now});
        return false;
    });
}

}  // namespace Luma::Input
