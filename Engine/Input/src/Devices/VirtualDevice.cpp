#include "Luma/Input/Devices/VirtualDevice.h"

namespace Luma::Input {

VirtualDevice::VirtualDevice(std::string displayName)
    : InputDevice(DeviceType::Virtual, std::move(displayName)) {}

u32 VirtualDevice::DefineControl(std::string name, std::string displayName,
                                 ControlType type, std::string category) {
    return AddControl(std::move(name), std::move(displayName), type,
                      std::move(category));
}

}  // namespace Luma::Input
