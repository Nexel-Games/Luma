#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Input/Runtime/InputState.h"

// A small rebindable layer over the polled InputState: named digital actions
// ("Jump") and named analog axes ("MoveForward") resolve to keys, so built-in
// gameplay reads intent rather than hard-coded keys. (Authored, device-agnostic
// actions live in the action-asset system: ActionMaps/ActionMap.h.)

namespace Luma::Input {

class KeyActionMap {
public:
    // A digital action fires while ANY of its bound keys is held.
    void BindAction(const std::string& name, Key key);
    // An axis sums +1 per held positive key and -1 per held negative key, then
    // clamps to [-1, 1]. Call once per positive/negative key pair.
    void BindAxis(const std::string& name, Key positiveKey, Key negativeKey);
    void Clear();

    bool Action(const InputState& in, const std::string& name) const;
    bool ActionPressed(const InputState& in, const std::string& name) const;
    f32 Axis(const InputState& in, const std::string& name) const;

    // The engine's default gameplay bindings:
    //   MoveForward  W / S        MoveRight  D / A        MoveUp  E / Q
    //   Sprint       Left/Right Shift          Jump    Space
    // plus arrow keys mirroring WASD. Used by the built-in controllers so a
    // fresh scene is playable with no setup.
    static const KeyActionMap& Default();

private:
    struct Axis1D {
        Key positive;
        Key negative;
    };
    std::unordered_map<std::string, std::vector<Key>> m_actions;
    std::unordered_map<std::string, std::vector<Axis1D>> m_axes;
};

}  // namespace Luma::Input
