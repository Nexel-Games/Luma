#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/Scene/Scene.h"

namespace Luma {
class DebugDraw;
// Builds a scene's derived NavigationWorld from serialized authoring components.
// Generated data is never saved; loading/PIE always starts from scene geometry.
bool BuildNavigation(Scene& scene, std::size_t* outObstacleCount = nullptr,
                     const std::vector<Navigation::Bounds>& externalObstacles = {},
                     std::string* error = nullptr);
// Editor-only authoring preview: respects each volume's Build On Load setting.
bool BuildNavigationPreview(Scene& scene);
void ClearNavigation(Scene& scene);

// Starts a path request for an actor with NavigationAgent + PathFollowing.
// The request is executed by the scene system and moves through the existing
// CharacterController input path; it never teleports transforms between corners.
bool RequestNavigationMove(Scene& scene, Entity entity, Math::Vec3 destination,
                           std::string* error = nullptr);
bool CancelNavigationMove(Scene& scene, Entity entity);
void DrawNavigationDebug(const Scene& scene, DebugDraw& draw);

}  // namespace Luma
