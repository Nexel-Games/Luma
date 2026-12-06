#pragma once

#include <unordered_map>

#include "Luma/Input/Devices/InputDevice.h"
#include "Luma/Input/Devices/KeyCodes.h"

// Keyboard device. Exposes one Button-typed control per key in the shared
// keyboard layout. The platform bridge forwards press/release by Key; this
// device caches a Key -> control-index map so that routing is an O(1) lookup
// with no per-event string work (spec §59).

namespace Luma::Input {

class KeyboardDevice final : public InputDevice {
public:
    KeyboardDevice();

    // Sets a key's pressed state. Unknown keys are ignored (returns false).
    bool SetKey(Key key, bool pressed, InputTime time);

    // Control index for a key, or -1 when the key is not in the layout.
    i32 ControlForKey(Key key) const noexcept;

private:
    std::unordered_map<i32, u32> m_keyToControl;  // Key value -> control index
};

}  // namespace Luma::Input
