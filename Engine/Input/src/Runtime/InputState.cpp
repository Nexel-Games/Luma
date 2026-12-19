#include "Luma/Input/Runtime/InputState.h"

namespace Luma::Input {

void InputState::OnKey(i32 key, bool down) {
    if (InKeyRange(key)) m_keyDown[static_cast<usize>(key)] = down;
}

void InputState::OnMouseButton(i32 button, bool down) {
    if (InButtonRange(button)) m_mouseDown[static_cast<usize>(button)] = down;
}

void InputState::OnMouseMove(f32 x, f32 y) {
    m_pos = {x, y};
    if (!m_havePos) {  // first sample this run: anchor so NewFrame yields zero delta
        m_prevPos = m_pos;
        m_havePos = true;
    }
}

void InputState::OnScroll(f32 deltaY) { m_scroll += deltaY; }

void InputState::SetGamepad(i32 pad, const GamepadSnapshot& state) {
    if (pad >= 0 && pad < kMaxGamepads) m_pads[static_cast<usize>(pad)] = state;
}

void InputState::NewFrame() {
    m_keyPrev = m_keyDown;
    m_mousePrev = m_mouseDown;
    m_delta = m_pos - m_prevPos;
    m_prevPos = m_pos;
    m_scroll = 0.0f;
}

void InputState::Reset() {
    m_keyDown.fill(false);
    m_keyPrev.fill(false);
    m_mouseDown.fill(false);
    m_mousePrev.fill(false);
    m_pos = {};
    m_prevPos = {};
    m_delta = {};
    m_havePos = false;
    m_scroll = 0.0f;
    m_pads.fill(GamepadSnapshot{});
}

bool InputState::KeyDown(Key key) const {
    const i32 k = static_cast<i32>(key);
    return InKeyRange(k) && m_keyDown[static_cast<usize>(k)];
}
bool InputState::KeyPressed(Key key) const {
    const i32 k = static_cast<i32>(key);
    return InKeyRange(k) && m_keyDown[static_cast<usize>(k)] && !m_keyPrev[static_cast<usize>(k)];
}
bool InputState::KeyReleased(Key key) const {
    const i32 k = static_cast<i32>(key);
    return InKeyRange(k) && !m_keyDown[static_cast<usize>(k)] && m_keyPrev[static_cast<usize>(k)];
}

bool InputState::MouseDown(MouseButton button) const {
    const i32 b = static_cast<i32>(button);
    return InButtonRange(b) && m_mouseDown[static_cast<usize>(b)];
}
bool InputState::MousePressed(MouseButton button) const {
    const i32 b = static_cast<i32>(button);
    return InButtonRange(b) && m_mouseDown[static_cast<usize>(b)] && !m_mousePrev[static_cast<usize>(b)];
}
bool InputState::MouseReleased(MouseButton button) const {
    const i32 b = static_cast<i32>(button);
    return InButtonRange(b) && !m_mouseDown[static_cast<usize>(b)] && m_mousePrev[static_cast<usize>(b)];
}

const GamepadSnapshot& InputState::Gamepad(i32 pad) const {
    static const GamepadSnapshot kRest{};
    if (pad < 0 || pad >= kMaxGamepads) return kRest;
    return m_pads[static_cast<usize>(pad)];
}

bool InputState::GamepadConnected(i32 pad) const { return Gamepad(pad).connected; }

bool InputState::GamepadButtonDown(i32 pad, GamepadButton button) const {
    const GamepadSnapshot& g = Gamepad(pad);
    switch (button) {
        case GamepadButton::South: return g.south;
        case GamepadButton::East: return g.east;
        case GamepadButton::West: return g.west;
        case GamepadButton::North: return g.north;
        case GamepadButton::LeftShoulder: return g.leftShoulder;
        case GamepadButton::RightShoulder: return g.rightShoulder;
        case GamepadButton::Select: return g.select;
        case GamepadButton::Start: return g.start;
        case GamepadButton::LeftStickPress: return g.leftStickPress;
        case GamepadButton::RightStickPress: return g.rightStickPress;
        case GamepadButton::DPadUp: return g.dpadUp;
        case GamepadButton::DPadRight: return g.dpadRight;
        case GamepadButton::DPadDown: return g.dpadDown;
        case GamepadButton::DPadLeft: return g.dpadLeft;
        case GamepadButton::Count: break;
    }
    return false;
}

Math::Vec2 InputState::GamepadStick(i32 pad, GamepadAxis stick) const {
    const GamepadSnapshot& g = Gamepad(pad);
    if (stick == GamepadAxis::RightStick) return {g.rightStickX, g.rightStickY};
    return {g.leftStickX, g.leftStickY};
}

f32 InputState::GamepadTrigger(i32 pad, GamepadAxis trigger) const {
    const GamepadSnapshot& g = Gamepad(pad);
    return trigger == GamepadAxis::RightTrigger ? g.rightTrigger : g.leftTrigger;
}

InputState& Runtime() {
    static InputState state;
    return state;
}

void FeedGamepads(const GamepadSnapshot* pads, int count) {
    if (pads == nullptr) return;
    for (int i = 0; i < count && i < InputState::kMaxGamepads; ++i)
        Runtime().SetGamepad(i, pads[i]);
}

}  // namespace Luma::Input
