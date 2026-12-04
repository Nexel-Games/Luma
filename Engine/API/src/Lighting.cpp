#include "Luma/API/Lighting.h"

#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::LightingApi {
namespace {

VoidResult RequireWrite(ApiContext& ctx) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    return ctx.RequireOwnerThread();
}

LightKind Convert(LightType t) {
    switch (t) {
        case LightType::Directional: return LightKind::Directional;
        case LightType::Point: return LightKind::Point;
        case LightType::Spot: return LightKind::Spot;
        case LightType::Tube: return LightKind::Tube;
        case LightType::Rect: return LightKind::Rect;
    }
    return LightKind::Point;
}

}  // namespace

#define API_GET_LIGHT(result_t)                                                             \
    const Entity e_ = ctx.Resolve(e);                                                         \
    if (e_ == kNullEntity) return result_t::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    const auto* lc = ctx.GetScene().Registry().try_get<LightComponent>(e_);                   \
    if (lc == nullptr) return result_t::Fail(Status::InvalidComponent, "No LightComponent");

#define API_EDIT_LIGHT                                                                       \
    if (VoidResult w_ = RequireWrite(ctx); !w_) return w_;                                   \
    const Entity e_ = ctx.Resolve(e);                                                          \
    if (e_ == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    auto* lc = ctx.GetScene().Registry().try_get<LightComponent>(e_);                         \
    if (lc == nullptr) return VoidResult::Fail(Status::InvalidComponent, "No LightComponent");

Result<LightKind> GetType(const ApiContext& ctx, EntityHandle e) {
    API_GET_LIGHT(Result<LightKind>)
    return Convert(lc->type);
}

Result<Math::Vec3> GetColor(const ApiContext& ctx, EntityHandle e) {
    API_GET_LIGHT(Result<Math::Vec3>)
    return lc->color;
}

VoidResult SetColor(ApiContext& ctx, EntityHandle e, Math::Vec3 color) {
    API_EDIT_LIGHT
    lc->color = color;
    return {};
}

Result<f32> GetIntensity(const ApiContext& ctx, EntityHandle e) {
    API_GET_LIGHT(Result<f32>)
    return lc->intensity;
}

VoidResult SetIntensity(ApiContext& ctx, EntityHandle e, f32 intensity) {
    if (intensity < 0.0f) return VoidResult::Fail(Status::InvalidParameter, "Intensity must be >= 0");
    API_EDIT_LIGHT
    lc->intensity = intensity;
    return {};
}

Result<f32> GetRange(const ApiContext& ctx, EntityHandle e) {
    API_GET_LIGHT(Result<f32>)
    return lc->range;
}

VoidResult SetRange(ApiContext& ctx, EntityHandle e, f32 range) {
    if (range < 0.0f) return VoidResult::Fail(Status::InvalidParameter, "Range must be >= 0");
    API_EDIT_LIGHT
    lc->range = range;
    lc->attenuationRadius = range;
    return {};
}

Result<Math::Vec2> GetSpotAngles(const ApiContext& ctx, EntityHandle e) {
    API_GET_LIGHT(Result<Math::Vec2>)
    return Math::Vec2{lc->innerAngleDeg, lc->outerAngleDeg};
}

VoidResult SetSpotAngles(ApiContext& ctx, EntityHandle e, f32 innerDeg, f32 outerDeg) {
    if (innerDeg < 0.0f || outerDeg < 0.0f || innerDeg > outerDeg) {
        return VoidResult::Fail(Status::InvalidParameter, "Require 0 <= inner <= outer");
    }
    API_EDIT_LIGHT
    lc->innerAngleDeg = innerDeg;
    lc->outerAngleDeg = outerDeg;
    return {};
}

Result<bool> GetCastShadows(const ApiContext& ctx, EntityHandle e) {
    API_GET_LIGHT(Result<bool>)
    return lc->castShadows;
}

VoidResult SetCastShadows(ApiContext& ctx, EntityHandle e, bool castShadows) {
    API_EDIT_LIGHT
    lc->castShadows = castShadows;
    return {};
}

}  // namespace Luma::API::LightingApi
