#include "Luma/API/Time.h"

namespace Luma::API::TimeApi {

f64 DeltaTime(const ApiContext& ctx) { return ctx.Time().deltaTime; }
f64 UnscaledDeltaTime(const ApiContext& ctx) { return ctx.Time().unscaledDeltaTime; }
f64 ElapsedTime(const ApiContext& ctx) { return ctx.Time().elapsedTime; }
u64 FrameCount(const ApiContext& ctx) { return ctx.Time().frameCount; }
f64 FixedDeltaTime(const ApiContext& ctx) { return ctx.Time().fixedDeltaTime; }
f64 GetTimeScale(const ApiContext& ctx) { return ctx.Time().timeScale; }

VoidResult SetTimeScale(ApiContext& ctx, f64 scale) {
    if (scale < 0.0) return VoidResult::Fail(Status::InvalidParameter, "Time scale must be >= 0");
    ctx.Time().timeScale = scale;
    return {};
}

}  // namespace Luma::API::TimeApi
