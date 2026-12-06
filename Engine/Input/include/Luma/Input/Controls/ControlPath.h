#pragma once

#include <string>
#include <string_view>

#include "Luma/Input/Core/InputTypes.h"

// Human-readable, serializable control identifier (spec §8). Examples:
//   <Keyboard>/w   <Mouse>/delta   <Gamepad>/leftStick   <Gamepad>/buttonSouth
//   <*>/submit     (wildcard device)
//
// The persistent binding representation is this path, never a raw OS key code
// (spec §8), so a generic action stays portable across device implementations.
// Parsing resolves the layout token into a DeviceType; the control segment is
// matched against a device's control names at resolution time.

namespace Luma::Input {

class ControlPath {
public:
    ControlPath() = default;

    // Parses "<Layout>/control[/sub]". Whitespace around the whole string is
    // tolerated; internal structure is validated. An unparseable string yields
    // an invalid ControlPath (IsValid() == false) rather than throwing.
    static ControlPath Parse(std::string_view path);

    // Builds a path from parts; `layout` may be "*" for a wildcard device.
    static ControlPath Make(DeviceType device, std::string_view control);

    bool IsValid() const noexcept { return m_valid; }

    // "Keyboard", "Gamepad", or "*" for a wildcard. Empty when invalid.
    const std::string& Layout() const noexcept { return m_layout; }
    // Control segment after the device token, e.g. "leftStick", "buttonSouth".
    const std::string& Control() const noexcept { return m_control; }

    bool IsWildcardDevice() const noexcept { return m_layout == "*"; }
    // Resolved device category; DeviceType::Unknown for a wildcard or an
    // unrecognized layout token (which is still a structurally valid path).
    DeviceType Device() const noexcept { return m_device; }

    // True when this path can target a device of the given type (exact match,
    // or a wildcard device path).
    bool MatchesDevice(DeviceType type) const noexcept {
        return IsWildcardDevice() || m_device == type;
    }

    // Canonical "<Layout>/Control" string (round-trips through Parse).
    std::string ToString() const;

    bool operator==(const ControlPath& o) const noexcept {
        return m_layout == o.m_layout && m_control == o.m_control;
    }
    bool operator!=(const ControlPath& o) const noexcept { return !(*this == o); }

private:
    bool m_valid = false;
    std::string m_layout;
    std::string m_control;
    DeviceType m_device = DeviceType::Unknown;
};

}  // namespace Luma::Input
