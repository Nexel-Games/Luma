#include "Luma/Input/Runtime/KeyActionMap.h"

#include <algorithm>

namespace Luma::Input {

void KeyActionMap::BindAction(const std::string& name, Key key) { m_actions[name].push_back(key); }

void KeyActionMap::BindAxis(const std::string& name, Key positiveKey, Key negativeKey) {
    m_axes[name].push_back({positiveKey, negativeKey});
}

void KeyActionMap::Clear() {
    m_actions.clear();
    m_axes.clear();
}

bool KeyActionMap::Action(const InputState& in, const std::string& name) const {
    auto it = m_actions.find(name);
    if (it == m_actions.end()) return false;
    for (Key key : it->second)
        if (in.KeyDown(key)) return true;
    return false;
}

bool KeyActionMap::ActionPressed(const InputState& in, const std::string& name) const {
    auto it = m_actions.find(name);
    if (it == m_actions.end()) return false;
    for (Key key : it->second)
        if (in.KeyPressed(key)) return true;
    return false;
}

f32 KeyActionMap::Axis(const InputState& in, const std::string& name) const {
    auto it = m_axes.find(name);
    if (it == m_axes.end()) return 0.0f;
    f32 value = 0.0f;
    for (const Axis1D& b : it->second) {
        if (in.KeyDown(b.positive)) value += 1.0f;
        if (in.KeyDown(b.negative)) value -= 1.0f;
    }
    return std::clamp(value, -1.0f, 1.0f);
}

const KeyActionMap& KeyActionMap::Default() {
    static const KeyActionMap map = [] {
        KeyActionMap m;
        m.BindAxis("MoveForward", Key::W, Key::S);
        m.BindAxis("MoveForward", Key::Up, Key::Down);
        m.BindAxis("MoveRight", Key::D, Key::A);
        m.BindAxis("MoveRight", Key::Right, Key::Left);
        m.BindAxis("MoveUp", Key::E, Key::Q);
        m.BindAction("Sprint", Key::LeftShift);
        m.BindAction("Sprint", Key::RightShift);
        m.BindAction("Jump", Key::Space);
        return m;
    }();
    return map;
}

}  // namespace Luma::Input
