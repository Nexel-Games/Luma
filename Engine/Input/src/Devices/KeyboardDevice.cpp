#include "Luma/Input/Devices/KeyboardDevice.h"

#include <string>

#include "KeyboardLayout.h"

namespace Luma::Input {

KeyboardDevice::KeyboardDevice() : InputDevice(DeviceType::Keyboard, "Keyboard") {
    for (const KeyLayoutEntry& e : KeyboardLayoutTable()) {
        const u32 index =
            AddControl(std::string(e.token), std::string(e.displayName),
                       ControlType::Key, std::string(e.category));
        m_keyToControl.emplace(static_cast<i32>(e.key), index);
    }
}

i32 KeyboardDevice::ControlForKey(Key key) const noexcept {
    auto it = m_keyToControl.find(static_cast<i32>(key));
    return it == m_keyToControl.end() ? -1 : static_cast<i32>(it->second);
}

bool KeyboardDevice::SetKey(Key key, bool pressed, InputTime time) {
    const i32 index = ControlForKey(key);
    if (index < 0) return false;
    Write(static_cast<u32>(index), InputValue::Bool(pressed), time);
    return true;
}

}  // namespace Luma::Input
