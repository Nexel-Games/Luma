#pragma once

#include "Luma/Core/Registration.h"
#include "Luma/Math/Math.h"

// One-call registration of the CRXSH physics integration with the engine:
//   * the physics ECS components (RigidBody + Box/Sphere/Capsule colliders),
//     into the component registry (serialization, Add Component menu, Inspector);
//   * the physics scene system, into the scene-system registry (Play Mode).
//
// The returned RegistrationSet owns everything; destroying it unregisters cleanly
// (used by tests, and by the editor/runtime which keeps it alive for the session).

namespace Luma {

class ComponentRegistry;
class SceneSystemRegistry;

// Registers into the process-wide registries (Components(), SceneSystems()).
RegistrationSet RegisterCrxshPhysics(Math::Vec3 gravity = Math::Vec3{0.0f, -9.81f, 0.0f});

// Registers into explicit registries (for tests / isolated worlds).
RegistrationSet RegisterCrxshPhysics(ComponentRegistry& components,
                                     SceneSystemRegistry& systems,
                                     Math::Vec3 gravity = Math::Vec3{0.0f, -9.81f, 0.0f});

}  // namespace Luma
