#pragma once

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"
#include "Luma/Math/Math.h"

// Lighting API — gameplay access to a LightComponent. Changes write the live
// component, which the renderer already consumes through the scene bridge. It
// introduces no new lighting algorithm.

namespace Luma::API::LightingApi {

enum class LightKind : u8 { Directional, Point, Spot, Tube, Rect };

Result<LightKind> GetType(const ApiContext& ctx, EntityHandle e);
Result<Math::Vec3> GetColor(const ApiContext& ctx, EntityHandle e);
VoidResult SetColor(ApiContext& ctx, EntityHandle e, Math::Vec3 color);
Result<f32> GetIntensity(const ApiContext& ctx, EntityHandle e);
VoidResult SetIntensity(ApiContext& ctx, EntityHandle e, f32 intensity);
Result<f32> GetRange(const ApiContext& ctx, EntityHandle e);
VoidResult SetRange(ApiContext& ctx, EntityHandle e, f32 range);
// Spot cone half-angles in degrees (inner = full-bright, outer = cutoff).
Result<Math::Vec2> GetSpotAngles(const ApiContext& ctx, EntityHandle e);
VoidResult SetSpotAngles(ApiContext& ctx, EntityHandle e, f32 innerDeg, f32 outerDeg);
Result<bool> GetCastShadows(const ApiContext& ctx, EntityHandle e);
VoidResult SetCastShadows(ApiContext& ctx, EntityHandle e, bool castShadows);

}  // namespace Luma::API::LightingApi
