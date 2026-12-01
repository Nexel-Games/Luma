#include "Luma/API/Camera.h"

#include <cmath>

#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::CameraApi {
namespace {

VoidResult RequireWrite(ApiContext& ctx) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    return ctx.RequireOwnerThread();
}

Math::Vec4 Mul(const Math::Mat4& m, const Math::Vec4& v) {
    return Math::Vec4{m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z + m.m[12] * v.w,
                      m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z + m.m[13] * v.w,
                      m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * v.w,
                      m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * v.w};
}

// Camera model matrix (translation + rotation, no scale).
Math::Mat4 CameraModel(const TransformComponent& t) {
    using namespace Math;
    return Translate(t.position) * RotateY(Radians(t.rotationEuler.y)) *
           RotateX(Radians(t.rotationEuler.x)) * RotateZ(Radians(t.rotationEuler.z));
}

}  // namespace

#define API_GET_CAMERA(result_t)                                                             \
    const Entity e_ = ctx.Resolve(e);                                                          \
    if (e_ == kNullEntity) return result_t::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    const auto* cc = ctx.GetScene().Registry().try_get<CameraComponent>(e_);                   \
    if (cc == nullptr) return result_t::Fail(Status::InvalidComponent, "No CameraComponent");

#define API_EDIT_CAMERA                                                                       \
    if (VoidResult w_ = RequireWrite(ctx); !w_) return w_;                                    \
    const Entity e_ = ctx.Resolve(e);                                                           \
    if (e_ == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve"); \
    auto* cc = ctx.GetScene().Registry().try_get<CameraComponent>(e_);                         \
    if (cc == nullptr) return VoidResult::Fail(Status::InvalidComponent, "No CameraComponent");

Result<f32> GetFieldOfView(const ApiContext& ctx, EntityHandle e) {
    API_GET_CAMERA(Result<f32>)
    return cc->fovYDegrees;
}

VoidResult SetFieldOfView(ApiContext& ctx, EntityHandle e, f32 fovYDegrees) {
    if (!(fovYDegrees > 0.0f && fovYDegrees < 180.0f)) {
        return VoidResult::Fail(Status::InvalidParameter, "FOV must be in (0, 180)");
    }
    API_EDIT_CAMERA
    cc->fovYDegrees = fovYDegrees;
    return {};
}

Result<Projection> GetProjection(const ApiContext& ctx, EntityHandle e) {
    API_GET_CAMERA(Result<Projection>)
    return cc->projection == ProjectionType::Orthographic ? Projection::Orthographic
                                                          : Projection::Perspective;
}

VoidResult SetProjection(ApiContext& ctx, EntityHandle e, Projection p) {
    API_EDIT_CAMERA
    cc->projection = (p == Projection::Orthographic) ? ProjectionType::Orthographic
                                                     : ProjectionType::Perspective;
    return {};
}

Result<f32> GetNearClip(const ApiContext& ctx, EntityHandle e) {
    API_GET_CAMERA(Result<f32>)
    return cc->nearZ;
}

VoidResult SetNearClip(ApiContext& ctx, EntityHandle e, f32 nearZ) {
    if (!(nearZ > 0.0f)) return VoidResult::Fail(Status::InvalidParameter, "Near plane must be > 0");
    API_EDIT_CAMERA
    if (nearZ >= cc->farZ) return VoidResult::Fail(Status::InvalidParameter, "Near must be < far");
    cc->nearZ = nearZ;
    return {};
}

Result<f32> GetFarClip(const ApiContext& ctx, EntityHandle e) {
    API_GET_CAMERA(Result<f32>)
    return cc->farZ;
}

VoidResult SetFarClip(ApiContext& ctx, EntityHandle e, f32 farZ) {
    API_EDIT_CAMERA
    if (farZ <= cc->nearZ) return VoidResult::Fail(Status::InvalidParameter, "Far must be > near");
    cc->farZ = farZ;
    return {};
}

Result<EntityHandle> GetPrimary(const ApiContext& ctx) {
    auto view = ctx.GetScene().Registry().view<const CameraComponent>();
    for (auto e : view) {
        if (view.get<const CameraComponent>(e).primary) return ctx.Handle(e);
    }
    return Result<EntityHandle>::Fail(Status::NotFound, "No primary camera in the scene");
}

VoidResult SetPrimary(ApiContext& ctx, EntityHandle e) {
    API_EDIT_CAMERA
    auto view = ctx.GetScene().Registry().view<CameraComponent>();
    for (auto other : view) view.get<CameraComponent>(other).primary = false;
    cc->primary = true;
    return {};
}

Result<Math::Vec3> WorldToScreen(const ApiContext& ctx, EntityHandle e, Math::Vec3 world,
                                 Math::Vec2 viewport) {
    API_GET_CAMERA(Result<Math::Vec3>)
    if (!(viewport.x > 0.0f && viewport.y > 0.0f)) {
        return Result<Math::Vec3>::Fail(Status::InvalidParameter, "Viewport must be positive");
    }
    const auto* tc = ctx.GetScene().Registry().try_get<TransformComponent>(e_);
    if (tc == nullptr) return Result<Math::Vec3>::Fail(Status::InvalidComponent, "Camera has no transform");
    const Math::Mat4 view = Math::Inverse(CameraModel(*tc));
    const Math::Mat4 proj = cc->ProjectionMatrix(Math::AspectRatio(viewport.x, viewport.y));
    const Math::Vec4 clip = Mul(proj, Mul(view, Math::Vec4{world.x, world.y, world.z, 1.0f}));
    if (clip.w <= 1e-6f) {
        return Result<Math::Vec3>::Fail(Status::InvalidOperation, "Point is behind the camera");
    }
    const Math::Vec3 ndc{clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
    return Math::Vec3{(ndc.x * 0.5f + 0.5f) * viewport.x, (ndc.y * 0.5f + 0.5f) * viewport.y, ndc.z};
}

Result<Math::Vec3> ScreenToWorldRay(const ApiContext& ctx, EntityHandle e, Math::Vec2 screen,
                                    Math::Vec2 viewport) {
    API_GET_CAMERA(Result<Math::Vec3>)
    if (!(viewport.x > 0.0f && viewport.y > 0.0f)) {
        return Result<Math::Vec3>::Fail(Status::InvalidParameter, "Viewport must be positive");
    }
    const auto* tc = ctx.GetScene().Registry().try_get<TransformComponent>(e_);
    if (tc == nullptr) return Result<Math::Vec3>::Fail(Status::InvalidComponent, "Camera has no transform");
    const Math::Mat4 view = Math::Inverse(CameraModel(*tc));
    const Math::Mat4 proj = cc->ProjectionMatrix(Math::AspectRatio(viewport.x, viewport.y));
    const Math::Mat4 invVP = Math::Inverse(proj * view);
    const f32 ndcX = (screen.x / viewport.x) * 2.0f - 1.0f;
    const f32 ndcY = (screen.y / viewport.y) * 2.0f - 1.0f;
    Math::Vec4 nearP = Mul(invVP, Math::Vec4{ndcX, ndcY, 0.0f, 1.0f});   // Vulkan near z = 0
    Math::Vec4 farP = Mul(invVP, Math::Vec4{ndcX, ndcY, 1.0f, 1.0f});    // far z = 1
    if (std::fabs(nearP.w) < 1e-6f || std::fabs(farP.w) < 1e-6f) {
        return Result<Math::Vec3>::Fail(Status::InvalidOperation, "Degenerate projection");
    }
    const Math::Vec3 n{nearP.x / nearP.w, nearP.y / nearP.w, nearP.z / nearP.w};
    const Math::Vec3 f{farP.x / farP.w, farP.y / farP.w, farP.z / farP.w};
    return Math::Normalize(f - n);
}

}  // namespace Luma::API::CameraApi
