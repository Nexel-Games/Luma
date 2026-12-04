#pragma once

#include <string>
#include <vector>

#include "Luma/Input/Actions/ActionTypes.h"
#include "Luma/Input/Bindings/InputBinding.h"
#include "Luma/Input/Core/Guid.h"
#include "Luma/Input/Core/InputValue.h"

// A logical gameplay operation, independent of hardware (spec §12). Gameplay
// requests the action ("Jump"), never a key. Authoring data only — no runtime
// phase/value state lives here (that belongs to the runtime instance, spec §22).

namespace Luma::Input {

struct InputAction {
    Guid id;
    std::string name;
    ActionType type = ActionType::Button;
    InputValueType valueType = InputValueType::Bool;  // expected value type (spec §14)
    bool enabledByDefault = true;

    // Initial-state check: when enabled, an already-actuated control at map
    // activation performs the action immediately; otherwise the control must
    // transition after activation (spec §23 — avoids unintended activations).
    bool initialStateCheck = false;

    // Flat binding list: composites are immediately followed by their parts.
    std::vector<InputBinding> bindings;

    // Action-level interactions / processors (apply across all bindings).
    std::vector<InputFeature> interactions;
    std::vector<InputFeature> processors;

    // Non-owning convenience lookups over `bindings`.
    InputBinding* FindBinding(const Guid& bindingId) noexcept;
    const InputBinding* FindBinding(const Guid& bindingId) const noexcept;
};

// The default expected value type for an action type, used when authoring a new
// action (Button->Bool, Value->Vector2 is common but left to the author).
InputValueType DefaultValueType(ActionType type) noexcept;

// Whether a binding's source control type can drive an action of the given
// value type, or needs an explicit converting processor (spec §14).
bool IsBindingValueCompatible(InputValueType actionValue, ControlType controlType) noexcept;

}  // namespace Luma::Input
