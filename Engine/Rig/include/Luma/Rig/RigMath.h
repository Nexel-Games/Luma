// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

// The engine <-> Luma Rig Builder (LRB) math boundary.
//
// LRB's core math is glm (column-major mat4, (x,y,z,w) right-handed quats).
// Luma's math (Luma::Math) is ALSO column-major with (x,y,z,w) right-handed
// quats and the same rotation sense (a positive angle about +Y sends +X toward
// -Z), so these conversions are straight element/component copies — no
// transpose, no handedness flip. Only Engine/Rig includes glm / LRB headers;
// everything above this module speaks Luma::Math.

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "Luma/Math/Math.h"
#include "Luma/Math/Quat.h"

namespace Luma::Rig {

Math::Vec3 ToLuma(const glm::vec3& v);
glm::vec3 ToGlm(const Math::Vec3& v);

Math::Mat4 ToLuma(const glm::mat4& m);
glm::mat4 ToGlm(const Math::Mat4& m);

Math::Quat ToLuma(const glm::quat& q);
glm::quat ToGlm(const Math::Quat& q);

}  // namespace Luma::Rig
