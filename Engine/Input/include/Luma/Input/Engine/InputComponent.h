#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Scene/ComponentRegistry.h"

// Native Player Input component (spec §25). Authoring/config data stored on an
// entity: which Input Action Asset to use and how to bring it up at play time.
// It does NOT own the runtime InputInstance here — the play-mode input system
// (Milestone F) creates and owns the instance from this config, so the Scene
// never stores mutable runtime input state (spec §22, §25). This keeps the
// component serializable and the future Player Controller able to consume it.

namespace Luma::Input {

struct InputComponent {
    std::string inputAsset;          // virtual path to a .linput asset
    std::string defaultActionMap;    // map enabled on start
    std::string defaultControlScheme;
    std::vector<std::string> globalMaps;  // maps kept active alongside the default
    bool autoEnableInput = true;     // enable the default map on play start
    bool inputEnabled = true;        // master enable for this entity's input
    i32 playerIndex = 0;             // local player slot (spec §26)
    std::string deviceAssignmentMode = "Auto";  // "Auto" | "Manual"
};

// Registers the Input component with the Scene ComponentRegistry. The returned
// token is RAII and must be held for the app lifetime (as with asset types).
Luma::RegistrationToken RegisterInputComponent(Luma::ComponentRegistry& registry);

}  // namespace Luma::Input

// Reflection specialization (declared here so ComponentRegistry::Register<T>
// sees it at instantiation).
namespace Luma {
template <>
const TypeInfo<Luma::Input::InputComponent>& GetTypeInfo<Luma::Input::InputComponent>();
}
