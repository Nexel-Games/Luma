// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "Luma/Rig/RigMath.h"

#include <glm/gtc/type_ptr.hpp>

#include <cstring>

// Both glm and Luma::Math store mat4 column-major (16 contiguous floats,
// element (row r, col c) at index c*4 + r) and quats as (x,y,z,w) with the same
// right-handed rotation sense. So mat4 is a straight 16-float copy and quat/vec
// are component copies — no transpose, no handedness flip.

namespace Luma::Rig {

Math::Vec3 ToLuma(const glm::vec3& v) { return {v.x, v.y, v.z}; }
glm::vec3 ToGlm(const Math::Vec3& v) { return {v.x, v.y, v.z}; }

Math::Mat4 ToLuma(const glm::mat4& m) {
    Math::Mat4 r;
    std::memcpy(r.m, glm::value_ptr(m), sizeof(float) * 16);
    return r;
}

glm::mat4 ToGlm(const Math::Mat4& m) { return glm::make_mat4(m.m); }

Math::Quat ToLuma(const glm::quat& q) { return {q.x, q.y, q.z, q.w}; }
glm::quat ToGlm(const Math::Quat& q) { return glm::quat(q.w, q.x, q.y, q.z); }

}  // namespace Luma::Rig
