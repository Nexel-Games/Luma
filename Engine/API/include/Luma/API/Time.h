#pragma once

#include "Luma/API/Context.h"
#include "Luma/API/Result.h"

// Time API — reports the timing the runtime loop supplies through the context's
// TimeState. It fabricates nothing: fixed delta is the simulation step, and
// time scale is the host-driven scalar. Gameplay time (scaled) is distinct from
// unscaled real time.

namespace Luma::API::TimeApi {

f64 DeltaTime(const ApiContext& ctx);
f64 UnscaledDeltaTime(const ApiContext& ctx);
f64 ElapsedTime(const ApiContext& ctx);
u64 FrameCount(const ApiContext& ctx);
f64 FixedDeltaTime(const ApiContext& ctx);
f64 GetTimeScale(const ApiContext& ctx);
VoidResult SetTimeScale(ApiContext& ctx, f64 scale);  // >= 0

}  // namespace Luma::API::TimeApi
