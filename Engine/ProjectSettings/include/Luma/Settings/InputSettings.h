#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// Per-project input bindings (Config/Input.json, section "Project.Input"): the
// named actions (button presses) and axes (a pair of keys giving -1/+1) the
// game queries, each bound to key tokens ("W", "Space", "MouseLeft"). This is
// the serialized source of truth edited in Project Settings; a runtime input
// map (Luma::Input::ActionMap) loads these tokens to resolve live device state.

namespace Luma::Settings {

inline constexpr std::string_view kInputConfigFile = "Input.json";
inline constexpr std::string_view kInputPageId = "Project.Input";

// A digital action with a primary and an optional secondary binding. An empty
// token means "unbound".
struct InputAction {
    std::string name;
    std::string primary;
    std::string secondary;
};

// A -1/+1 axis driven by a positive and a negative key, scaled by `scale`.
struct InputAxis {
    std::string name;
    std::string positive;
    std::string negative;
    f32 scale = 1.0f;
};

struct InputSettings {
    std::vector<InputAction> actions;
    std::vector<InputAxis> axes;

    InputSettings();  // installs a conventional default binding set
};

// The key tokens the editor offers in its pickers (includes "" shown as "None").
const std::vector<std::string>& KnownKeyTokens();
bool IsKnownKeyToken(std::string_view token);  // "" counts as known (unbound)

void Sanitize(InputSettings& s);  // trims names, drops nameless entries, dedupes
SerialValue SaveInput(const InputSettings& s);
InputSettings LoadInput(const SerialValue& section);  // Null/missing -> defaults

}  // namespace Luma::Settings
