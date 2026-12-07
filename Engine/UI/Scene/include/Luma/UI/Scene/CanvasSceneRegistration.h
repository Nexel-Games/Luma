#pragma once

#include "Luma/Core/Registration.h"
#include "Luma/UI/Scene/CanvasSceneSystem.h"

// One-call registration of the runtime UI canvas system with the scene-system
// registry (Play Mode). The caller supplies an AssetLoader that turns a
// CanvasComponent's virtual asset path into a loaded Canvas Asset (the editor
// and the standalone runtime each resolve paths their own way).
//
// The returned RegistrationToken owns the entry; destroying it unregisters.

namespace Luma {

class SceneSystemRegistry;

// Registers into the process-wide registry (SceneSystems()).
RegistrationToken RegisterCanvasSystem(CanvasSceneSystem::AssetLoader loader);

// Registers into an explicit registry (for tests / isolated worlds).
RegistrationToken RegisterCanvasSystem(SceneSystemRegistry& registry,
                                       CanvasSceneSystem::AssetLoader loader);

}  // namespace Luma
