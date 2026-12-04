#pragma once

#include <string>
#include <vector>

#include "Luma/Input/Core/Guid.h"
#include "Luma/Input/Core/InputTypes.h"

// A Control Scheme defines a compatible device set and the binding group its
// controls come from (spec §20). Distinct from an Action Map: a map is what the
// player can do; a scheme is which devices/bindings they use to do it (spec §20).

namespace Luma::Input {

struct SchemeDevice {
    DeviceType type = DeviceType::Unknown;
    std::string layout;   // layout token as authored (keeps unknown layouts)
    bool optional = false;
};

struct ControlScheme {
    Guid id;
    std::string name;          // "Keyboard and Mouse", "Gamepad"
    std::string bindingGroup;  // group token bindings reference (e.g. "KBM", "Gamepad")
    std::vector<SchemeDevice> devices;

    // True when every required device type is present in `available`.
    bool IsSatisfiedBy(const std::vector<DeviceType>& available) const;

    // Count of required (non-optional) devices — used to prefer the most
    // specific satisfied scheme.
    usize RequiredDeviceCount() const;
};

// Chooses the best scheme for a device set: among schemes satisfied by
// `available`, the one requiring the most devices (most specific) wins; ties
// resolve to declaration order. Returns nullptr when none is satisfied.
const ControlScheme* SelectControlScheme(const std::vector<ControlScheme>& schemes,
                                         const std::vector<DeviceType>& available);

}  // namespace Luma::Input
