#pragma once

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/Math/Math.h"

// Camera API — gameplay access to a CameraComponent's projection, plus
// world/screen conversions computed from the camera's transform and projection.
// Editor fly-camera behaviour is deliberately not exposed as gameplay camera
// behaviour.

namespace Luma::API::CameraApi {

enum class Projection : u8 { Perspective, Orthographic };

Result<f32> GetFieldOfView(const ApiContext& ctx, EntityHandle e);
VoidResult SetFieldOfView(ApiContext& ctx, EntityHandle e, f32 fovYDegrees);
Result<Projection> GetProjection(const ApiContext& ctx, EntityHandle e);
VoidResult SetProjection(ApiContext& ctx, EntityHandle e, Projection p);
Result<f32> GetNearClip(const ApiContext& ctx, EntityHandle e);
VoidResult SetNearClip(ApiContext& ctx, EntityHandle e, f32 nearZ);
Result<f32> GetFarClip(const ApiContext& ctx, EntityHandle e);
VoidResult SetFarClip(ApiContext& ctx, EntityHandle e, f32 farZ);

// Primary camera (CameraComponent::primary). GetPrimary returns the first
// entity whose camera is primary.
Result<EntityHandle> GetPrimary(const ApiContext& ctx);
VoidResult SetPrimary(ApiContext& ctx, EntityHandle e);

// Conversions. `viewport` is the render target size in pixels. Screen coords
// are pixels with origin at the top-left. WorldToScreen returns z = depth
// (0..1); a point behind the camera reports InvalidOperation.
Result<Math::Vec3> WorldToScreen(const ApiContext& ctx, EntityHandle e, Math::Vec3 world,
                                 Math::Vec2 viewport);
// Returns a world-space ray direction (unit) through the screen pixel.
Result<Math::Vec3> ScreenToWorldRay(const ApiContext& ctx, EntityHandle e, Math::Vec2 screen,
                                    Math::Vec2 viewport);

}  // namespace Luma::API::CameraApi
