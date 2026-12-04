#include "Luma/API/Entity.h"

#include <entt/entt.hpp>

#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::EntityApi {
namespace {

VoidResult RequireWrite(ApiContext& ctx, Permission perm) {
    if (VoidResult p = ctx.RequirePermission(perm); !p) return p;
    return ctx.RequireOwnerThread();
}

}  // namespace

Result<EntityHandle> Create(ApiContext& ctx, const std::string& name) {
    if (VoidResult w = RequireWrite(ctx, Permission::CreateEntities); !w) {
        return Result<EntityHandle>::Fail(w.GetError().status, w.GetError().message);
    }
    return ctx.Handle(ctx.GetScene().CreateEntity(name));
}

VoidResult Destroy(ApiContext& ctx, EntityHandle entity) {
    if (VoidResult w = RequireWrite(ctx, Permission::DestroyEntities); !w) return w;
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    ctx.GetScene().DestroyEntity(e);
    return {};
}

Result<EntityHandle> Duplicate(ApiContext& ctx, EntityHandle entity) {
    if (VoidResult w = RequireWrite(ctx, Permission::CreateEntities); !w) {
        return Result<EntityHandle>::Fail(w.GetError().status, w.GetError().message);
    }
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) {
        return Result<EntityHandle>::Fail(Status::InvalidEntity, "Entity does not resolve");
    }
    Scene& scene = ctx.GetScene();
    const Entity copy = DuplicateSubtree(scene, e);
    if (copy == kNullEntity) {
        return Result<EntityHandle>::Fail(Status::InvalidOperation, "Entity cannot be duplicated");
    }
    if (auto* name = scene.Registry().try_get<NameComponent>(copy)) {
        name->name = scene.UniqueEntityName(name->name);
    }
    return ctx.Handle(copy);
}

bool IsValid(const ApiContext& ctx, EntityHandle entity) { return ctx.IsValid(entity); }

Result<std::string> GetName(const ApiContext& ctx, EntityHandle entity) {
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) {
        return Result<std::string>::Fail(Status::InvalidEntity, "Entity does not resolve");
    }
    if (const auto* name = ctx.GetScene().Registry().try_get<NameComponent>(e)) {
        return name->name;
    }
    return std::string{};
}

VoidResult SetName(ApiContext& ctx, EntityHandle entity, const std::string& name) {
    if (VoidResult w = RequireWrite(ctx, Permission::WriteComponents); !w) return w;
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    ctx.GetScene().Registry().emplace_or_replace<NameComponent>(e, NameComponent{name});
    return {};
}

Result<u64> GetId(const ApiContext& ctx, EntityHandle entity) {
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return Result<u64>::Fail(Status::InvalidEntity, "Entity does not resolve");
    return static_cast<u64>(entt::to_integral(e));
}

Result<EntityHandle> GetParent(const ApiContext& ctx, EntityHandle entity) {
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) {
        return Result<EntityHandle>::Fail(Status::InvalidEntity, "Entity does not resolve");
    }
    const Entity parent = ParentOf(ctx.GetScene(), e);
    return parent == kNullEntity ? EntityHandle::Invalid() : ctx.Handle(parent);
}

VoidResult SetParent(ApiContext& ctx, EntityHandle child, EntityHandle parent) {
    if (VoidResult w = RequireWrite(ctx, Permission::WriteComponents); !w) return w;
    const Entity c = ctx.Resolve(child);
    if (c == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Child does not resolve");
    Entity p = kNullEntity;
    if (!parent.IsNull()) {
        p = ctx.Resolve(parent);
        if (p == kNullEntity) {
            return VoidResult::Fail(Status::InvalidEntity, "Parent does not resolve");
        }
    }
    if (!Luma::SetParent(ctx.GetScene(), c, p)) {
        return VoidResult::Fail(Status::InvalidOperation,
                                "Reparent rejected (cycle, self-parent, or invalid)");
    }
    return {};
}

VoidResult RemoveParent(ApiContext& ctx, EntityHandle entity) {
    return SetParent(ctx, entity, EntityHandle::Invalid());
}

std::vector<EntityHandle> GetChildren(const ApiContext& ctx, EntityHandle entity) {
    std::vector<EntityHandle> out;
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return out;
    for (Entity child : ChildrenOf(ctx.GetScene(), e)) out.push_back(ctx.Handle(child));
    return out;
}

std::vector<EntityHandle> GetDescendants(const ApiContext& ctx, EntityHandle entity) {
    std::vector<EntityHandle> out;
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return out;
    for (Entity d : DescendantsOf(ctx.GetScene(), e)) out.push_back(ctx.Handle(d));
    return out;
}

Result<bool> IsDescendantOf(const ApiContext& ctx, EntityHandle ancestor, EntityHandle entity) {
    const Entity a = ctx.Resolve(ancestor);
    const Entity e = ctx.Resolve(entity);
    if (a == kNullEntity || e == kNullEntity) {
        return Result<bool>::Fail(Status::InvalidEntity, "Entity does not resolve");
    }
    return Luma::IsDescendantOf(ctx.GetScene(), a, e);
}

Result<bool> IsActive(const ApiContext& ctx, EntityHandle entity) {
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return Result<bool>::Fail(Status::InvalidEntity, "Entity does not resolve");
    return !ctx.GetScene().Registry().all_of<EditorHiddenComponent>(e);
}

VoidResult SetActive(ApiContext& ctx, EntityHandle entity, bool active) {
    if (VoidResult w = RequireWrite(ctx, Permission::WriteComponents); !w) return w;
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto& reg = ctx.GetScene().Registry();
    if (active) {
        reg.remove<EditorHiddenComponent>(e);
    } else if (!reg.all_of<EditorHiddenComponent>(e)) {
        reg.emplace<EditorHiddenComponent>(e);
    }
    return {};
}

Result<bool> HasComponent(const ApiContext& ctx, EntityHandle entity, const std::string& type) {
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return Result<bool>::Fail(Status::InvalidEntity, "Entity does not resolve");
    const ComponentDesc* desc = Components().Find(type);
    if (desc == nullptr) {
        return Result<bool>::Fail(Status::InvalidComponent, "Unknown component type '" + type + "'");
    }
    return desc->has && desc->has(ctx.GetScene(), e);
}

std::vector<std::string> ComponentTypes(const ApiContext& ctx, EntityHandle entity) {
    std::vector<std::string> out;
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return out;
    for (const ComponentDesc* desc : ComponentsOf(ctx.GetScene(), e)) {
        if (desc != nullptr) out.push_back(desc->id);
    }
    return out;
}

}  // namespace Luma::API::EntityApi
