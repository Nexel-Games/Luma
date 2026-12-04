#pragma once

#include <functional>
#include <string>

#include "Luma/Input/Core/Guid.h"
#include "Luma/Input/Core/InputTypes.h"
#include "Luma/Input/Core/InputValue.h"
#include "Luma/Input/Evaluation/ActionPhase.h"

// Action lifecycle event payload (spec §29). Dispatched by an InputInstance when
// an action starts, performs or cancels. Carries enough identity to route the
// event without the receiver re-reading the instance. Identifiers are stable
// Guids, never display names alone (spec §54).

namespace Luma::Input {

class InputInstance;

struct ActionEvent {
    const InputInstance* instance = nullptr;
    Guid mapId;
    Guid actionId;
    std::string mapName;
    std::string actionName;
    ActionPhase phase = ActionPhase::Waiting;
    InputValue value;
    Guid bindingId;        // triggering binding
    DeviceId device = DeviceId::Invalid;  // triggering device
    u32 control = 0;       // triggering control index
    InputTime time = 0.0;
    std::string interaction;  // interaction type that drove the event ("" = default)
};

using ActionCallback = std::function<void(const ActionEvent&)>;

}  // namespace Luma::Input
