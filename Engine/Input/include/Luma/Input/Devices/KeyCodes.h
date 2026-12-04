#pragma once

#include <string_view>

#include "Luma/Core/Types.h"

// Luma logical key / button identifiers. The numeric values intentionally match
// the GLFW key codes the platform layer already emits (Luma/Core/Events.h
// carries raw GLFW codes as i32), so the platform bridge maps a code to a Key
// with a checked cast rather than a translation table. The rest of the input
// system refers only to these named constants and to control-path tokens — the
// GLFW coupling is confined to this numeric correspondence.

namespace Luma::Input {

enum class Key : i32 {
    Unknown = -1,
    Space = 32,
    Apostrophe = 39,
    Comma = 44,
    Minus = 45,
    Period = 46,
    Slash = 47,
    Num0 = 48, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Semicolon = 59,
    Equal = 61,
    A = 65, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    LeftBracket = 91,
    Backslash = 92,
    RightBracket = 93,
    GraveAccent = 96,
    Escape = 256,
    Enter = 257,
    Tab = 258,
    Backspace = 259,
    Insert = 260,
    Delete = 261,
    Right = 262,
    Left = 263,
    Down = 264,
    Up = 265,
    PageUp = 266,
    PageDown = 267,
    Home = 268,
    End = 269,
    CapsLock = 280,
    F1 = 290, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Keypad0 = 320, Keypad1, Keypad2, Keypad3, Keypad4,
    Keypad5, Keypad6, Keypad7, Keypad8, Keypad9,
    KeypadEnter = 335,
    LeftShift = 340,
    LeftControl = 341,
    LeftAlt = 342,
    LeftSuper = 343,
    RightShift = 344,
    RightControl = 345,
    RightAlt = 346,
    RightSuper = 347,
};

enum class MouseButton : i32 {
    Left = 0,
    Right = 1,
    Middle = 2,
    Button4 = 3,
    Button5 = 4,
};

// Standard gamepad buttons (SDL/Xbox-style naming, layout-agnostic — spec §5).
enum class GamepadButton : u8 {
    South = 0,  // A / Cross
    East,       // B / Circle
    West,       // X / Square
    North,      // Y / Triangle
    LeftShoulder,
    RightShoulder,
    Select,  // Back / Share
    Start,   // Menu / Options
    LeftStickPress,
    RightStickPress,
    DPadUp,
    DPadRight,
    DPadDown,
    DPadLeft,
    Count
};

enum class GamepadAxis : u8 {
    LeftStick = 0,   // Vector2
    RightStick,      // Vector2
    LeftTrigger,     // Analog 0..1
    RightTrigger,    // Analog 0..1
    Count
};

// The control-path token for a keyboard key (e.g. Key::W -> "w",
// Key::Space -> "space", Key::LeftShift -> "leftShift"). Empty for keys that
// are not part of the keyboard layout. Used both to build the Keyboard device
// and to resolve a path back to a key.
std::string_view KeyControlToken(Key key) noexcept;
std::string_view KeyDisplayName(Key key) noexcept;

}  // namespace Luma::Input
