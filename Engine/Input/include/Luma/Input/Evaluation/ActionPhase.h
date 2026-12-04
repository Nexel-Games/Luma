#pragma once

#include <string_view>

#include "Luma/Core/Types.h"

// The explicit action state machine (spec §15). Interactions drive transitions
// between these phases; the runtime instance (Milestone D) owns a phase per
// active action. Typical button lifecycle: Waiting → Started → Performed →
// (Canceled) → Waiting. Different interactions use different valid sequences.

namespace Luma::Input {

enum class ActionPhase : u8 {
    Disabled = 0,  // the action is not currently evaluated
    Waiting,       // enabled, no active interaction in progress
    Started,       // an interaction began (control actuated / press detected)
    Performed,     // the interaction's success condition was met this update
    Canceled,      // the interaction ended without (or after) performing
    Count
};

const char* ToString(ActionPhase phase) noexcept;

}  // namespace Luma::Input
