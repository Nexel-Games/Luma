#pragma once

#include "Luma/Math/Math.h"
#include "Luma/ProMesh/EditableMesh.h"

namespace Luma::ProMesh {

struct MeshRayHit {
    bool hit = false;
    f32 t = 0.0f;
    u32 face = 0;
    Math::Vec3 point{0.0f, 0.0f, 0.0f};
    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
};

// Ray/mesh intersection in world space. `model` transforms the mesh into the
// world. Triangles are fan-triangulated exactly as BuildRenderMesh does.
bool RaycastMesh(const EditableMesh& mesh, const Math::Mat4& model, const Math::Vec3& origin,
                 const Math::Vec3& direction, MeshRayHit& out);

// Closest point on the mesh's triangles to `point` (world space). Used for
// surface snapping and placement.
bool ClosestPointOnMesh(const EditableMesh& mesh, const Math::Mat4& model, const Math::Vec3& point,
                        Math::Vec3& outPoint, Math::Vec3& outNormal, u32* outFace = nullptr);

}  // namespace Luma::ProMesh
