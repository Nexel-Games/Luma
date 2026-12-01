#pragma once

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"
#include "Luma/Math/Math.h"

// Transform API — gameplay access to an entity's TransformComponent.
//
// Luma's Outliner hierarchy is world-space and non-propagating: an entity's
// TransformComponent already holds its world placement, so for ordinary
// entities local and world transforms coincide. (Imported skeleton joints are
// the exception; their world matrix comes from the skeleton bind chain.) Every
// setter rejects non-finite input so a bad value cannot corrupt a transform.

namespace Luma::API::TransformApi {

// --- Position ---
Result<Math::Vec3> GetLocalPosition(const ApiContext& ctx, EntityHandle e);
VoidResult SetLocalPosition(ApiContext& ctx, EntityHandle e, Math::Vec3 p);
Result<Math::Vec3> GetWorldPosition(const ApiContext& ctx, EntityHandle e);
VoidResult SetWorldPosition(ApiContext& ctx, EntityHandle e, Math::Vec3 p);
VoidResult Translate(ApiContext& ctx, EntityHandle e, Math::Vec3 delta);

// --- Rotation (Euler degrees; the engine's authoritative rotation model) ---
Result<Math::Vec3> GetEulerAngles(const ApiContext& ctx, EntityHandle e);
VoidResult SetEulerAngles(ApiContext& ctx, EntityHandle e, Math::Vec3 degrees);
VoidResult Rotate(ApiContext& ctx, EntityHandle e, Math::Vec3 deltaDegrees);

// --- Scale ---
Result<Math::Vec3> GetLocalScale(const ApiContext& ctx, EntityHandle e);
VoidResult SetLocalScale(ApiContext& ctx, EntityHandle e, Math::Vec3 s);
VoidResult ApplyScale(ApiContext& ctx, EntityHandle e, Math::Vec3 factor);

// --- Direction vectors (unit, world space) ---
Result<Math::Vec3> Forward(const ApiContext& ctx, EntityHandle e);  // local +Z
Result<Math::Vec3> Right(const ApiContext& ctx, EntityHandle e);    // local +X
Result<Math::Vec3> Up(const ApiContext& ctx, EntityHandle e);       // local +Y

// --- Utilities ---
VoidResult LookAt(ApiContext& ctx, EntityHandle e, Math::Vec3 target, Math::Vec3 up);
Result<Math::Mat4> GetWorldMatrix(const ApiContext& ctx, EntityHandle e);
Result<Math::Mat4> GetLocalMatrix(const ApiContext& ctx, EntityHandle e);
Result<Math::Vec3> TransformPoint(const ApiContext& ctx, EntityHandle e, Math::Vec3 localPoint);
Result<Math::Vec3> InverseTransformPoint(const ApiContext& ctx, EntityHandle e, Math::Vec3 worldPoint);
Result<Math::Vec3> TransformDirection(const ApiContext& ctx, EntityHandle e, Math::Vec3 localDir);
Result<Math::Vec3> InverseTransformDirection(const ApiContext& ctx, EntityHandle e, Math::Vec3 worldDir);

// Full transform value (position / Euler / scale).
Result<TransformValue> GetTransform(const ApiContext& ctx, EntityHandle e);
VoidResult SetTransform(ApiContext& ctx, EntityHandle e, const TransformValue& t);

}  // namespace Luma::API::TransformApi
