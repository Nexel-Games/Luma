#include "Luma/UI/Scene/CanvasSceneRegistration.h"

#include <memory>

#include "Luma/Scene/SceneSystems.h"

namespace Luma {

RegistrationToken RegisterCanvasSystem(SceneSystemRegistry& registry,
                                       CanvasSceneSystem::AssetLoader loader) {
    // Order 200: after gameplay/physics so canvases reflect the frame's final
    // state before rendering.
    return registry.Register(std::make_unique<CanvasSceneSystem>(std::move(loader)), /*order=*/200);
}

RegistrationToken RegisterCanvasSystem(CanvasSceneSystem::AssetLoader loader) {
    return RegisterCanvasSystem(SceneSystems(), std::move(loader));
}

}  // namespace Luma
