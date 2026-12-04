#pragma once

#include <string>
#include <vector>

#include "Luma/Input/Actions/InputAction.h"
#include "Luma/Input/Core/Guid.h"

// An Action Map groups actions for one gameplay context (Player, Vehicle, UI,
// …) (spec §11). Maps are authoring data; runtime activation state belongs to
// the input instance, never the shared asset (spec §11, §22). Arbitrary maps
// are allowed — nothing here is hardcoded to Player/Vehicle (spec §11, §63).

namespace Luma::Input {

struct ActionMap {
    Guid id;
    std::string name;
    std::vector<InputAction> actions;

    InputAction* FindAction(std::string_view actionName) noexcept;
    const InputAction* FindAction(std::string_view actionName) const noexcept;
    InputAction* FindAction(const Guid& actionId) noexcept;
    const InputAction* FindAction(const Guid& actionId) const noexcept;
};

}  // namespace Luma::Input
