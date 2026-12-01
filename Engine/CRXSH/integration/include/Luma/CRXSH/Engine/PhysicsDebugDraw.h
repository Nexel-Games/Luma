#pragma once

#include "Luma/Math/Math.h"

// Physics debug visualization: collider wireframes and deformable surfaces,
// drawn through the engine's DebugDraw. The editor calls these each frame when
// Show -> Physics is on (colliders work on the authoring or play scene;
// deformables need an active play session).

namespace Luma {

class Scene;
class DebugDraw;

// Box / sphere / capsule collider wireframes for every physics collider in the
// scene (green by default). Entity scale is baked into the drawn shape.
void DrawPhysicsColliders(const Scene& scene, DebugDraw& dd,
                          const Math::Vec3& color = Math::Vec3{0.25f, 1.0f, 0.35f});

// Cloth and soft-body surfaces as wireframe triangle edges (cyan by default),
// read from the running simulation. No-op if `scene` has no active physics
// session.
void DrawPhysicsDeformables(Scene& scene, DebugDraw& dd,
                            const Math::Vec3& color = Math::Vec3{0.25f, 0.8f, 1.0f});

}  // namespace Luma
