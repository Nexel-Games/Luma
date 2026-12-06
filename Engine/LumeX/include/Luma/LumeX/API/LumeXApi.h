#pragma once

#include <string_view>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Registration.h"
#include "Luma/API/Result.h"
#include "Luma/Math/Math.h"

// LumeX API — the LumeX particle & VFX gameplay surface in the Unified Engine API.
//
// Exposes typed C++ functions over ApiContext as well as dynamic ApiRegistry
// registration ("LumeX" namespace) so C++, Lua, and XGraph share one surface.
// Living in LumaLumeX keeps Engine/API free of any LumeX dependency.

namespace Luma::API::LumeXApi {

Result<EntityHandle> SpawnAtLocation(ApiContext& ctx, std::string_view templateOrAsset,
                                     Math::Vec3 position, bool autoActivate = true,
                                     bool autoDestroy = false);
VoidResult Activate(ApiContext& ctx, EntityHandle entity, bool reset = false);
VoidResult Deactivate(ApiContext& ctx, EntityHandle entity, bool immediate = false);
VoidResult Pause(ApiContext& ctx, EntityHandle entity);
VoidResult Resume(ApiContext& ctx, EntityHandle entity);
VoidResult Reset(ApiContext& ctx, EntityHandle entity);

VoidResult SetSpawnRate(ApiContext& ctx, EntityHandle entity, u32 emitterIndex, f32 rate);
VoidResult TriggerBurst(ApiContext& ctx, EntityHandle entity, u32 emitterIndex, u32 count);

VoidResult SetFloatParameter(ApiContext& ctx, EntityHandle entity, std::string_view name, f32 value);
VoidResult SetVec3Parameter(ApiContext& ctx, EntityHandle entity, std::string_view name, Math::Vec3 value);
VoidResult SetColorParameter(ApiContext& ctx, EntityHandle entity, std::string_view name, Math::Vec4 color);

Result<u32> GetActiveParticleCount(const ApiContext& ctx, EntityHandle entity);
Result<bool> IsActive(const ApiContext& ctx, EntityHandle entity);

// Registers all LumeX functions under the "LumeX" namespace in `registry`.
// Idempotent per registry. Returns the number of functions newly registered.
usize RegisterLumeXApi(ApiRegistry& registry);

}  // namespace Luma::API::LumeXApi
