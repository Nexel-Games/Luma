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

InputState& Runtime() {
    static InputState state;
    return state;
}

}  // namespace Luma::Input
