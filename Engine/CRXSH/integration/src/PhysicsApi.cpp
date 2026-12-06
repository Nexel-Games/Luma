#include "Luma/CRXSH/Engine/PhysicsApi.h"

#include <cmath>

#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::PhysicsApi {
namespace {

bool Finite(Math::Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

PhysicsSceneSystem* SystemFor(ApiContext& ctx) {
    return ActivePhysicsSystem(ctx.GetScene());
}

}  // namespace

Result<PhysicsRayHit> Raycast(ApiContext& ctx, Math::Vec3 origin, Math::Vec3 direction,
                              f32 maxDistance, u32 layerMask) {
    using R = Result<PhysicsRayHit>;
    if (VoidResult p = ctx.RequirePermission(Permission::ReadScene); !p) return R::Fail(p.GetStatus(), p.GetError().message);
    if (!Finite(origin) || !Finite(direction))
        return R::Fail(Status::InvalidParameter, "Raycast origin/direction must be finite");

    PhysicsSceneSystem* sys = SystemFor(ctx);
    if (!sys) return R::Fail(Status::ResourceUnavailable, "No active physics simulation for this scene");

    PhysicsRayHit hit;
    if (!sys->Raycast(ctx.GetScene(), origin, direction, maxDistance, hit, layerMask))
        return R::Fail(Status::NotFound, "Raycast hit nothing");
    return hit;
}

VoidResult ApplyImpulse(ApiContext& ctx, EntityHandle entity, Math::Vec3 impulse) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    if (VoidResult t = ctx.RequireOwnerThread(); !t) return t;
    if (!Finite(impulse)) return VoidResult::Fail(Status::InvalidParameter, "Impulse must be finite");
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    PhysicsSceneSystem* sys = SystemFor(ctx);
    if (!sys) return VoidResult::Fail(Status::ResourceUnavailable, "No active physics simulation");
    if (!sys->ApplyImpulse(ctx.GetScene(), e, impulse))
        return VoidResult::Fail(Status::InvalidOperation, "Entity has no dynamic body");
    return {};
}

VoidResult ApplyForce(ApiContext& ctx, EntityHandle entity, Math::Vec3 force) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    if (VoidResult t = ctx.RequireOwnerThread(); !t) return t;
    if (!Finite(force)) return VoidResult::Fail(Status::InvalidParameter, "Force must be finite");
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    PhysicsSceneSystem* sys = SystemFor(ctx);
    if (!sys) return VoidResult::Fail(Status::ResourceUnavailable, "No active physics simulation");
    if (!sys->ApplyForce(ctx.GetScene(), e, force))
        return VoidResult::Fail(Status::InvalidOperation, "Entity has no dynamic body");
    return {};
}

VoidResult SetLinearVelocity(ApiContext& ctx, EntityHandle entity, Math::Vec3 velocity) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    if (VoidResult t = ctx.RequireOwnerThread(); !t) return t;
    if (!Finite(velocity)) return VoidResult::Fail(Status::InvalidParameter, "Velocity must be finite");
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    PhysicsSceneSystem* sys = SystemFor(ctx);
    if (!sys) return VoidResult::Fail(Status::ResourceUnavailable, "No active physics simulation");
    if (!sys->SetLinearVelocity(ctx.GetScene(), e, velocity))
        return VoidResult::Fail(Status::InvalidOperation, "Entity has no body");
    return {};
}

Result<Math::Vec3> GetLinearVelocity(ApiContext& ctx, EntityHandle entity) {
    using R = Result<Math::Vec3>;
    if (VoidResult p = ctx.RequirePermission(Permission::ReadScene); !p) return R::Fail(p.GetStatus(), p.GetError().message);
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return R::Fail(Status::InvalidEntity, "Entity does not resolve");
    PhysicsSceneSystem* sys = SystemFor(ctx);
    if (!sys) return R::Fail(Status::ResourceUnavailable, "No active physics simulation");
    Math::Vec3 v{};
    if (!sys->GetLinearVelocity(ctx.GetScene(), e, v))
        return R::Fail(Status::InvalidOperation, "Entity has no body");
    return v;
}

Result<std::vector<PhysicsContactEvent>> DrainContactEvents(ApiContext& ctx) {
    using R = Result<std::vector<PhysicsContactEvent>>;
    if (VoidResult p = ctx.RequirePermission(Permission::Events); !p) return R::Fail(p.GetStatus(), p.GetError().message);
    PhysicsSceneSystem* sys = SystemFor(ctx);
    if (!sys) return R::Fail(Status::ResourceUnavailable, "No active physics simulation");
    return sys->DrainContactEvents(ctx.GetScene());
}

}  // namespace Luma::API::PhysicsApi
