#pragma once

#include "Luma/API/Context.h"
#include "Luma/API/Registration.h"
#include "Luma/API/Result.h"
#include "Luma/Math/Math.h"

// Lumenite API — the Lumenite Global Illumination gameplay & runtime surface
// in the Unified Engine API.
//
// Exposes typed C++ functions over ApiContext as well as dynamic ApiRegistry
// registration ("Lumenite" namespace) so C++, Lua, and XGraph share one surface.
// Living in LumaLumenite keeps Engine/API free of any Lumenite dependency.

namespace Luma::API::LumeniteApi {

Result<bool> IsGIEnabled(const ApiContext& ctx);
VoidResult SetGIEnabled(ApiContext& ctx, bool enabled);
Result<bool> IsReflectionsEnabled(const ApiContext& ctx);
VoidResult SetReflectionsEnabled(ApiContext& ctx, bool enabled);

Result<i32> GetQuality(const ApiContext& ctx);
VoidResult SetQuality(ApiContext& ctx, i32 quality);
VoidResult SetIndirectLightingIntensity(ApiContext& ctx, f32 intensity);
VoidResult SetDebugMode(ApiContext& ctx, i32 debugMode);

VoidResult InvalidateRegion(ApiContext& ctx, Math::Vec3 minBounds, Math::Vec3 maxBounds);
VoidResult InvalidateAll(ApiContext& ctx);
VoidResult RequestRefresh(ApiContext& ctx, f32 budgetHint = 1.0f);

Result<Math::Vec3> SampleIrradiance(const ApiContext& ctx, Math::Vec3 worldPos,
                                    Math::Vec3 normal = {0.0f, 1.0f, 0.0f});
Result<u32> GetActiveProbeCount(const ApiContext& ctx);

// Registers all Lumenite functions under the "Lumenite" namespace in `registry`.
// Idempotent per registry. Returns the number of functions newly registered.
usize RegisterLumeniteApi(ApiRegistry& registry);

}  // namespace Luma::API::LumeniteApi
