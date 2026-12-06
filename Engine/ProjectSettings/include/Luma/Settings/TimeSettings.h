#pragma once

#include <string_view>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// Per-project time settings (Config/Time.json, section "Project.Time"): the
// wall-clock scaling and delta-time clamping the main loop applies. The fixed
// update step itself lives with the Simulation settings (Scene); this governs
// how real time maps onto game time around it.

namespace Luma::Settings {

inline constexpr std::string_view kTimeConfigFile = "Time.json";
inline constexpr std::string_view kTimePageId = "Project.Time";

struct TimeSettings {
    // Multiplier from real time to game time (1 = normal, 0 = frozen, 2 = 2x).
    f32 timeScale = 1.0f;
    // Upper bound on a single frame's delta (seconds) handed to the update,
    // so a hitch or a breakpoint cannot make objects tunnel ("spiral of death").
    f32 maximumDeltaTime = 0.1f;
    // Pause game time while the window is unfocused.
    bool pauseWhenUnfocused = false;
};

void Sanitize(TimeSettings& s);
SerialValue SaveTime(const TimeSettings& s);
TimeSettings LoadTime(const SerialValue& section);  // Null/missing -> defaults

}  // namespace Luma::Settings
