#pragma once

#include <string_view>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Registration.h"
#include "Luma/API/Result.h"
#include "Luma/Math/Math.h"

// Waterscape API — the Waterscape water & buoyancy gameplay surface in the
// Unified Engine API.
//
// Exposes typed C++ functions over ApiContext as well as dynamic ApiRegistry
// registration ("Waterscape" namespace) so C++, Lua, and XGraph share one surface.
// Living in LumaWaterscape keeps Engine/API free of any Waterscape dependency.

namespace Luma::API::WaterscapeApi {

Result<EntityHandle> FindWaterBody(const ApiContext& ctx, Math::Vec3 point,
                                   std::string_view kindFilter = "Any");
Result<f32> SampleWaterHeight(const ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point);
Result<Math::Vec3> SampleWaterNormal(const ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point);
Result<Math::Vec3> SampleWaterFlow(const ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point,
                                   f32 depth = 0.0f);
Result<bool> IsUnderwater(const ApiContext& ctx, Math::Vec3 point, bool includeCrests = true);
Result<bool> IsPointExcluded(const ApiContext& ctx, Math::Vec3 point);

VoidResult SetWaterLevel(ApiContext& ctx, EntityHandle waterBody, f32 level);
VoidResult SetWaterFlowSpeed(ApiContext& ctx, EntityHandle waterBody, f32 speed);
VoidResult SetWaveIntensity(ApiContext& ctx, EntityHandle waterBody, f32 intensity);
VoidResult AddWaterDisturbance(ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point,
                               f32 strength, f32 radius = 2.0f);

// Registers all Waterscape functions under the "Waterscape" namespace in `registry`.
// Idempotent per registry. Returns the number of functions newly registered.
usize RegisterWaterscapeApi(ApiRegistry& registry);

}  // namespace Luma::API::WaterscapeApi
