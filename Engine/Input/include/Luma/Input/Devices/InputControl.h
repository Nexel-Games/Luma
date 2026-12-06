#pragma once

#include <string>

#include "Luma/Input/Core/InputTypes.h"

// Static description of one control exposed by a device layout (spec §7). The
// mutable per-frame value lives in the owning InputDevice's state arrays, keyed
// by this control's index, so a control descriptor itself stays immutable and
// shareable.

namespace Luma::Input {

struct InputControl {
    std::string name;         // path token, e.g. "w", "leftStick", "buttonSouth"
    std::string displayName;  // human label, e.g. "W", "Left Stick", "A Button"
    ControlType type = ControlType::Button;
    u32 index = 0;            // position within the device's control array

    // Optional grouping for the editor control picker (spec §39), e.g.
    // "Letters", "Face Buttons", "Triggers". Empty when uncategorized.
    std::string category;
};

}  // namespace Luma::Input
