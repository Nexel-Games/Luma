#include "Luma/API/Transform.h"

#include <cmath>

#include "Luma/Scene/Components.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::TransformApi {
namespace {

bool Finite(Math::Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

VoidResult RequireWrite(ApiContext& ctx) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    return ctx.RequireOwnerThread();
}

// Rotate a direction vector by a column-major matrix (ignores translation).
Math::Vec3 RotateByMatrix(const Math::Mat4& m, Math::Vec3 v) {
    return Math::Vec3{m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z,
                      m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z,
                      m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z};
}

// Transform a point by a column-major matrix (w = 1).
Math::Vec3 TransformByMatrix(const Math::Mat4& m, Math::Vec3 v) {
    return Math::Vec3{m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z + m.m[12],
                      m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z + m.m[13],
                      m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14]};
}

Math::Mat4 RotationMatrix(const TransformComponent& t) {
    using namespace Math;
    return RotateY(Radians(t.rotationEuler.y)) * RotateX(Radians(t.rotationEuler.x)) *
           RotateZ(Radians(t.rotationEuler.z));
}

bool IsJoint(const Scene& scene, Entity e) {
    return scene.Registry().all_of<SkeletonJointComponent>(e);
}

}  // namespace

#define API_GET_TRANSFORM(result_t)                                                     \
    const Entity e_ = ctx.Resolve(e);                                                    \
    if (e_ == kNullEntity)                                                               \
        return result_t::Fail(Status::InvalidEntity, "Entity does not resolve");         \
    const auto* tc = ctx.GetScene().Registry().try_get<TransformComponent>(e_);          \
    if (tc == nullptr)                                                                    \
        return result_t::Fail(Status::InvalidComponent, "Entity has no TransformComponent");

#define API_EDIT_TRANSFORM                                                               \
    if (VoidResult w_ = RequireWrite(ctx); !w_) return w_;                               \
    const Entity e_ = ctx.Resolve(e);                                                     \
    if (e_ == kNullEntity)                                                                \
        return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");        \
    auto* tc = ctx.GetScene().Registry().try_get<TransformComponent>(e_);                 \
    if (tc == nullptr)                                                                     \
        return VoidResult::Fail(Status::InvalidComponent, "Entity has no TransformComponent");

Result<Math::Vec3> GetLocalPosition(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<Math::Vec3>)
    return tc->position;
}

VoidResult SetLocalPosition(ApiContext& ctx, EntityHandle e, Math::Vec3 p) {
    if (!Finite(p)) return VoidResult::Fail(Status::InvalidParameter, "Non-finite position");
    API_EDIT_TRANSFORM
    tc->position = p;
    return {};
}

Result<Math::Vec3> GetWorldPosition(const ApiContext& ctx, EntityHandle e) {
    const Entity e_ = ctx.Resolve(e);
    if (e_ == kNullEntity) return Result<Math::Vec3>::Fail(Status::InvalidEntity, "Entity does not resolve");
    if (IsJoint(ctx.GetScene(), e_)) {
        const Math::Mat4 w = SkeletonJointWorldMatrix(ctx.GetScene(), e_);
        return Math::Vec3{w.m[12], w.m[13], w.m[14]};
    }
    const auto* tc = ctx.GetScene().Registry().try_get<TransformComponent>(e_);
    if (tc == nullptr) return Result<Math::Vec3>::Fail(Status::InvalidComponent, "No TransformComponent");
    return tc->position;  // Luma hierarchy is world-space: local == world for ordinary entities
}

VoidResult SetWorldPosition(ApiContext& ctx, EntityHandle e, Math::Vec3 p) {
    return SetLocalPosition(ctx, e, p);  // world == local for ordinary entities
}

VoidResult Translate(ApiContext& ctx, EntityHandle e, Math::Vec3 delta) {
    if (!Finite(delta)) return VoidResult::Fail(Status::InvalidParameter, "Non-finite delta");
    API_EDIT_TRANSFORM
    tc->position = tc->position + delta;
    return {};
}

Result<Math::Vec3> GetEulerAngles(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<Math::Vec3>)
    return tc->rotationEuler;
}

VoidResult SetEulerAngles(ApiContext& ctx, EntityHandle e, Math::Vec3 degrees) {
    if (!Finite(degrees)) return VoidResult::Fail(Status::InvalidParameter, "Non-finite rotation");
    API_EDIT_TRANSFORM
    tc->rotationEuler = degrees;
    return {};
}

VoidResult Rotate(ApiContext& ctx, EntityHandle e, Math::Vec3 deltaDegrees) {
    if (!Finite(deltaDegrees)) return VoidResult::Fail(Status::InvalidParameter, "Non-finite rotation");
    API_EDIT_TRANSFORM
    tc->rotationEuler = tc->rotationEuler + deltaDegrees;
    return {};
}

Result<Math::Vec3> GetLocalScale(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<Math::Vec3>)
    return tc->scale;
}

VoidResult SetLocalScale(ApiContext& ctx, EntityHandle e, Math::Vec3 s) {
    if (!Finite(s)) return VoidResult::Fail(Status::InvalidParameter, "Non-finite scale");
    API_EDIT_TRANSFORM
    tc->scale = s;
    return {};
}

VoidResult ApplyScale(ApiContext& ctx, EntityHandle e, Math::Vec3 factor) {
    if (!Finite(factor)) return VoidResult::Fail(Status::InvalidParameter, "Non-finite scale factor");
    API_EDIT_TRANSFORM
    tc->scale = Math::Vec3{tc->scale.x * factor.x, tc->scale.y * factor.y, tc->scale.z * factor.z};
    return {};
}

Result<Math::Vec3> Forward(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<Math::Vec3>)
    return Math::Normalize(RotateByMatrix(RotationMatrix(*tc), Math::Vec3{0, 0, 1}));
}

Result<Math::Vec3> Right(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<Math::Vec3>)
    return Math::Normalize(RotateByMatrix(RotationMatrix(*tc), Math::Vec3{1, 0, 0}));
}

Result<Math::Vec3> Up(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<Math::Vec3>)
    return Math::Normalize(RotateByMatrix(RotationMatrix(*tc), Math::Vec3{0, 1, 0}));
}

VoidResult LookAt(ApiContext& ctx, EntityHandle e, Math::Vec3 target, Math::Vec3 /*up*/) {
    if (!Finite(target)) return VoidResult::Fail(Status::InvalidParameter, "Non-finite target");
    API_EDIT_TRANSFORM
    Math::Vec3 dir = target - tc->position;
    const f32 len = std::sqrt(Math::Dot(dir, dir));
    if (len <= 1e-6f) return VoidResult::Fail(Status::InvalidOperation, "Target coincides with entity");
    dir = dir * (1.0f / len);
    const f32 pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, dir.y)));
    const f32 yaw = std::atan2(dir.x, dir.z);
    constexpr f32 kRadToDeg = 180.0f / Math::kPi;
    tc->rotationEuler = Math::Vec3{pitch * kRadToDeg, yaw * kRadToDeg, 0.0f};
    return {};
}

Result<Math::Mat4> GetWorldMatrix(const ApiContext& ctx, EntityHandle e) {
    const Entity e_ = ctx.Resolve(e);
    if (e_ == kNullEntity) return Result<Math::Mat4>::Fail(Status::InvalidEntity, "Entity does not resolve");
    if (IsJoint(ctx.GetScene(), e_)) return SkeletonJointWorldMatrix(ctx.GetScene(), e_);
    const auto* tc = ctx.GetScene().Registry().try_get<TransformComponent>(e_);
    if (tc == nullptr) return Result<Math::Mat4>::Fail(Status::InvalidComponent, "No TransformComponent");
    return tc->Matrix();
}

Result<Math::Mat4> GetLocalMatrix(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<Math::Mat4>)
    return tc->Matrix();
}

Result<Math::Vec3> TransformPoint(const ApiContext& ctx, EntityHandle e, Math::Vec3 localPoint) {
    Result<Math::Mat4> w = GetWorldMatrix(ctx, e);
    if (!w) return Result<Math::Vec3>::Fail(w.GetError().status, w.GetError().message);
    return TransformByMatrix(w.Value(), localPoint);
}

Result<Math::Vec3> InverseTransformPoint(const ApiContext& ctx, EntityHandle e, Math::Vec3 worldPoint) {
    Result<Math::Mat4> w = GetWorldMatrix(ctx, e);
    if (!w) return Result<Math::Vec3>::Fail(w.GetError().status, w.GetError().message);
    return TransformByMatrix(Math::Inverse(w.Value()), worldPoint);
}

Result<Math::Vec3> TransformDirection(const ApiContext& ctx, EntityHandle e, Math::Vec3 localDir) {
    Result<Math::Mat4> w = GetWorldMatrix(ctx, e);
    if (!w) return Result<Math::Vec3>::Fail(w.GetError().status, w.GetError().message);
    return RotateByMatrix(w.Value(), localDir);
}

Result<Math::Vec3> InverseTransformDirection(const ApiContext& ctx, EntityHandle e, Math::Vec3 worldDir) {
    Result<Math::Mat4> w = GetWorldMatrix(ctx, e);
    if (!w) return Result<Math::Vec3>::Fail(w.GetError().status, w.GetError().message);
    return RotateByMatrix(Math::Inverse(w.Value()), worldDir);
}

Result<TransformValue> GetTransform(const ApiContext& ctx, EntityHandle e) {
    API_GET_TRANSFORM(Result<TransformValue>)
    return TransformValue{tc->position, tc->rotationEuler, tc->scale};
}

VoidResult SetTransform(ApiContext& ctx, EntityHandle e, const TransformValue& t) {
    if (!Finite(t.position) || !Finite(t.eulerDegrees) || !Finite(t.scale)) {
        return VoidResult::Fail(Status::InvalidParameter, "Non-finite transform");
    }
    API_EDIT_TRANSFORM
    tc->position = t.position;
    tc->rotationEuler = t.eulerDegrees;
    tc->scale = t.scale;
    return {};
}

}  // namespace Luma::API::TransformApi
