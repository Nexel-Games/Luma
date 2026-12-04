#include "KeyboardLayout.h"

namespace Luma::Input {

namespace {

// Categories (spec §39 control-picker hierarchy).
constexpr std::string_view kLetters = "Letters";
constexpr std::string_view kNumbers = "Numbers";
constexpr std::string_view kFunction = "Function Keys";
constexpr std::string_view kModifiers = "Modifiers";
constexpr std::string_view kNavigation = "Navigation Keys";
constexpr std::string_view kKeypad = "Keypad";
constexpr std::string_view kOther = "Other";

constexpr KeyLayoutEntry kLayout[]{
    // Letters.
    {Key::A, "a", "A", kLetters}, {Key::B, "b", "B", kLetters},
    {Key::C, "c", "C", kLetters}, {Key::D, "d", "D", kLetters},
    {Key::E, "e", "E", kLetters}, {Key::F, "f", "F", kLetters},
    {Key::G, "g", "G", kLetters}, {Key::H, "h", "H", kLetters},
    {Key::I, "i", "I", kLetters}, {Key::J, "j", "J", kLetters},
    {Key::K, "k", "K", kLetters}, {Key::L, "l", "L", kLetters},
    {Key::M, "m", "M", kLetters}, {Key::N, "n", "N", kLetters},
    {Key::O, "o", "O", kLetters}, {Key::P, "p", "P", kLetters},
    {Key::Q, "q", "Q", kLetters}, {Key::R, "r", "R", kLetters},
    {Key::S, "s", "S", kLetters}, {Key::T, "t", "T", kLetters},
    {Key::U, "u", "U", kLetters}, {Key::V, "v", "V", kLetters},
    {Key::W, "w", "W", kLetters}, {Key::X, "x", "X", kLetters},
    {Key::Y, "y", "Y", kLetters}, {Key::Z, "z", "Z", kLetters},
    // Numbers.
    {Key::Num0, "0", "0", kNumbers}, {Key::Num1, "1", "1", kNumbers},
    {Key::Num2, "2", "2", kNumbers}, {Key::Num3, "3", "3", kNumbers},
    {Key::Num4, "4", "4", kNumbers}, {Key::Num5, "5", "5", kNumbers},
    {Key::Num6, "6", "6", kNumbers}, {Key::Num7, "7", "7", kNumbers},
    {Key::Num8, "8", "8", kNumbers}, {Key::Num9, "9", "9", kNumbers},
    // Function keys.
    {Key::F1, "f1", "F1", kFunction}, {Key::F2, "f2", "F2", kFunction},
    {Key::F3, "f3", "F3", kFunction}, {Key::F4, "f4", "F4", kFunction},
    {Key::F5, "f5", "F5", kFunction}, {Key::F6, "f6", "F6", kFunction},
    {Key::F7, "f7", "F7", kFunction}, {Key::F8, "f8", "F8", kFunction},
    {Key::F9, "f9", "F9", kFunction}, {Key::F10, "f10", "F10", kFunction},
    {Key::F11, "f11", "F11", kFunction}, {Key::F12, "f12", "F12", kFunction},
    // Modifiers.
    {Key::LeftShift, "leftShift", "Left Shift", kModifiers},
    {Key::RightShift, "rightShift", "Right Shift", kModifiers},
    {Key::LeftControl, "leftCtrl", "Left Ctrl", kModifiers},
    {Key::RightControl, "rightCtrl", "Right Ctrl", kModifiers},
    {Key::LeftAlt, "leftAlt", "Left Alt", kModifiers},
    {Key::RightAlt, "rightAlt", "Right Alt", kModifiers},
    {Key::LeftSuper, "leftMeta", "Left Meta", kModifiers},
    {Key::RightSuper, "rightMeta", "Right Meta", kModifiers},
    {Key::CapsLock, "capsLock", "Caps Lock", kModifiers},
    // Navigation.
    {Key::Up, "upArrow", "Up Arrow", kNavigation},
    {Key::Down, "downArrow", "Down Arrow", kNavigation},
    {Key::Left, "leftArrow", "Left Arrow", kNavigation},
    {Key::Right, "rightArrow", "Right Arrow", kNavigation},
    {Key::Home, "home", "Home", kNavigation},
    {Key::End, "end", "End", kNavigation},
    {Key::PageUp, "pageUp", "Page Up", kNavigation},
    {Key::PageDown, "pageDown", "Page Down", kNavigation},
    {Key::Insert, "insert", "Insert", kNavigation},
    {Key::Delete, "delete", "Delete", kNavigation},
    // Other printable / control keys.
    {Key::Space, "space", "Space", kOther},
    {Key::Enter, "enter", "Enter", kOther},
    {Key::Escape, "escape", "Escape", kOther},
    {Key::Tab, "tab", "Tab", kOther},
    {Key::Backspace, "backspace", "Backspace", kOther},
    {Key::Minus, "minus", "-", kOther},
    {Key::Equal, "equals", "=", kOther},
    {Key::LeftBracket, "leftBracket", "[", kOther},
    {Key::RightBracket, "rightBracket", "]", kOther},
    {Key::Backslash, "backslash", "\\", kOther},
    {Key::Semicolon, "semicolon", ";", kOther},
    {Key::Apostrophe, "quote", "'", kOther},
    {Key::Comma, "comma", ",", kOther},
    {Key::Period, "period", ".", kOther},
    {Key::Slash, "slash", "/", kOther},
    {Key::GraveAccent, "backquote", "`", kOther},
    // Keypad (subset).
    {Key::Keypad0, "numpad0", "Numpad 0", kKeypad},
    {Key::Keypad1, "numpad1", "Numpad 1", kKeypad},
    {Key::Keypad2, "numpad2", "Numpad 2", kKeypad},
    {Key::Keypad5, "numpad5", "Numpad 5", kKeypad},
    {Key::KeypadEnter, "numpadEnter", "Numpad Enter", kKeypad},
};

}  // namespace

std::span<const KeyLayoutEntry> KeyboardLayoutTable() noexcept {
    return kLayout;
}

}  // namespace Luma::Input
