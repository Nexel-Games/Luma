#pragma once

#include <string_view>

#include "Luma/Core/Types.h"

// Fundamental enumerations and scalar aliases shared across the Gameplay Input
// System. Kept dependency-light (Core types only) so every input module — and
// the editor — can include it without pulling in device, asset or runtime code.

namespace Luma::Input {

// Monotonic input timestamp, in seconds, sourced from the platform input clock.
// Interactions evaluate against wall-clock duration, never frame counts, so a
// hold or tap behaves identically regardless of frame rate (spec §18, §27).
using InputTime = f64;

// Stable runtime identifier for a connected device. Assigned by the device
// manager, never reused within a session, and distinct from a device's layout
// or display name (spec §5: separate physical identity from logical actions).
enum class DeviceId : u32 { Invalid = 0 };

// Logical category of an input device. The layout name used in control paths
// (e.g. "<Keyboard>") derives from this but devices of the same type may still
// expose different physical controls (spec §5: do not assume identical layouts).
enum class DeviceType : u8 {
    Unknown = 0,
    Keyboard,
    Mouse,
    Gamepad,
    Touchscreen,
    Joystick,
    FlightStick,
    SteeringWheel,
    Pedals,
    GenericHID,
    Virtual,  // synthetic / injected device (legitimate test infrastructure)
    Count
};

const char* ToString(DeviceType type) noexcept;
// Layout token as it appears inside a control path's angle brackets, e.g.
// DeviceType::Keyboard -> "Keyboard". Empty for Unknown/Count.
const char* DeviceLayoutName(DeviceType type) noexcept;
// Inverse of DeviceLayoutName; DeviceType::Unknown when unrecognized.
DeviceType DeviceTypeFromLayout(std::string_view layout) noexcept;

// The physical/semantic shape of a single control. Determines the natural value
// type a control produces and how bindings validate against an action's value
// type (spec §7, §14). Distinct from InputValueType: several control types
// (Button, Key) still produce a Bool/Float value.
enum class ControlType : u8 {
    Button = 0,       // pressed / released, 0 or 1
    Key,              // keyboard key — a button with a scancode identity
    Axis1D,           // signed scalar, -1..1 (e.g. a composed WASD axis)
    Analog,           // unsigned scalar, 0..1 (trigger)
    Stick,            // normalized 2D vector (analog stick)
    Vector2,          // generic 2D value
    Vector3,          // generic 3D value
    PointerPosition,  // screen-space coordinates
    Delta,            // relative 2D movement during an update (mouse delta)
    Scroll,           // 2D scroll delta
    DPad,             // directional pad composed into a 2D vector
    Count
};

const char* ToString(ControlType type) noexcept;

}  // namespace Luma::Input
