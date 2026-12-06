#pragma once

#include "Luma/Core/Registration.h"
#include "Luma/Scene/SceneSystems.h"

// The engine's built-in scene systems — the gameplay that runs during Play with
// no plugin or user script. Registered into the process-wide SceneSystems() on
// first access (like RegisterBuiltinComponents for ComponentRegistry), so both
// the editor's Play-in-Editor and the standalone runtime get them.

namespace Luma {

// Registers the built-in scene systems (currently the input-driven
// ControllerSystem) into `registry`. The returned set owns the registrations.
RegistrationSet RegisterBuiltinSceneSystems(SceneSystemRegistry& registry);

}  // namespace Luma
