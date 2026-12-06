#include "Luma/Input/Core/InputTypes.h"

namespace Luma::Input {

const char* ToString(DeviceType type) noexcept {
    switch (type) {
        case DeviceType::Keyboard: return "Keyboard";
        case DeviceType::Mouse: return "Mouse";
        case DeviceType::Gamepad: return "Gamepad";
        case DeviceType::Touchscreen: return "Touchscreen";
        case DeviceType::Joystick: return "Joystick";
        case DeviceType::FlightStick: return "FlightStick";
        case DeviceType::SteeringWheel: return "SteeringWheel";
        case DeviceType::Pedals: return "Pedals";
        case DeviceType::GenericHID: return "GenericHID";
        case DeviceType::Virtual: return "Virtual";
        case DeviceType::Unknown:
        case DeviceType::Count: break;
    }
    return "Unknown";
}

const char* DeviceLayoutName(DeviceType type) noexcept {
    // The layout token equals the enum name for every real device category.
    switch (type) {
        case DeviceType::Unknown:
        case DeviceType::Count: return "";
        default: return ToString(type);
    }
}

DeviceType DeviceTypeFromLayout(std::string_view layout) noexcept {
    for (u8 i = 1; i < static_cast<u8>(DeviceType::Count); ++i) {
        auto t = static_cast<DeviceType>(i);
        if (layout == DeviceLayoutName(t)) return t;
    }
    return DeviceType::Unknown;
}

const char* ToString(ControlType type) noexcept {
    switch (type) {
        case ControlType::Button: return "Button";
        case ControlType::Key: return "Key";
        case ControlType::Axis1D: return "Axis1D";
        case ControlType::Analog: return "Analog";
        case ControlType::Stick: return "Stick";
        case ControlType::Vector2: return "Vector2";
        case ControlType::Vector3: return "Vector3";
        case ControlType::PointerPosition: return "PointerPosition";
        case ControlType::Delta: return "Delta";
        case ControlType::Scroll: return "Scroll";
        case ControlType::Count: break;
    }
    return "Unknown";
}

}  // namespace Luma::Input
