#pragma once

#include "Luma/Input/Devices/InputDevice.h"

// Synthetic input device for injected, deterministic input (spec §60). It is
// legitimate test and tooling infrastructure — not a substitute for hardware
// support — and is explicitly typed DeviceType::Virtual so the debugger and any
// hardware-only reporting never mistake it for a physical device. Tests build a
// layout with DefineControl and drive it with the base Write API.

namespace Luma::Input {

class VirtualDevice final : public InputDevice {
public:
    explicit VirtualDevice(std::string displayName = "Virtual Device");

    // Adds a control and returns its index. Exposes the protected base method so
    // tests/tools can shape an arbitrary device.
    u32 DefineControl(std::string name, std::string displayName, ControlType type,
                      std::string category = {});
};

}  // namespace Luma::Input
