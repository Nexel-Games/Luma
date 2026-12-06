#include "Luma/API/Scene.h"

#include <entt/entt.hpp>

#include "Luma/Asset/AssetRegistry.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Scene/Prefab.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::SceneApi {

SceneHandle Active(const ApiContext& ctx) { return ctx.GetSceneHandle(); }

Result<std::string> Name(const ApiContext&) {
    // The engine does not yet store a scene display name on the Scene object; the
    // name lives on the .lscene asset path. Report empty rather than fabricate.
    return std::string{};
}

bool IsValid(const ApiContext&) { return true; }  // a context is always bound to a scene

usize EntityCount(const ApiContext& ctx) { return ctx.GetScene().EntityCount(); }

Result<EntityHandle> CreateEntity(ApiContext& ctx, const std::string& name) {
    if (VoidResult p = ctx.RequirePermission(Permission::CreateEntities); !p) {
        return Result<EntityHandle>::Fail(p.GetError().status, p.GetError().message);
    }
    if (VoidResult t = ctx.RequireOwnerThread(); !t) {
        return Result<EntityHandle>::Fail(t.GetError().status, t.GetError().message);
    }
    const Entity e = ctx.GetScene().CreateEntity(name);
    return ctx.Handle(e);
}

VoidResult DestroyEntity(ApiContext& ctx, EntityHandle entity) {
    if (VoidResult p = ctx.RequirePermission(Permission::DestroyEntities); !p) return p;
    if (VoidResult t = ctx.RequireOwnerThread(); !t) return t;
    const Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) {
        return VoidResult::Fail(Status::InvalidEntity, "Entity handle does not resolve");
    }
    ctx.GetScene().DestroyEntity(e);
    return {};
}

Result<EntityHandle> FindById(const ApiContext& ctx, u64 rawId) {
    const Entity e = static_cast<Entity>(static_cast<u32>(rawId));
    if (!ctx.GetScene().IsValid(e)) {
        return Result<EntityHandle>::Fail(Status::InvalidEntity, "No live entity with that id");
    }
    return ctx.Handle(e);
}

std::vector<EntityHandle> FindByName(const ApiContext& ctx, const std::string& name) {
    std::vector<EntityHandle> out;
    const Scene& scene = ctx.GetScene();
    auto view = scene.Registry().view<const NameComponent>();
    for (auto e : view) {
        if (view.get<const NameComponent>(e).name == name) out.push_back(ctx.Handle(e));
    }
    return out;
}

std::vector<EntityHandle> RootEntities(const ApiContext& ctx) {
    std::vector<EntityHandle> out;
    const Scene& scene = ctx.GetScene();
    auto view = scene.Registry().view<const NameComponent>();
    for (auto e : view) {
        if (ParentOf(scene, e) == kNullEntity) out.push_back(ctx.Handle(e));
    }
    return out;
}

std::vector<EntityHandle> AllEntities(const ApiContext& ctx) {
    std::vector<EntityHandle> out;
    const Scene& scene = ctx.GetScene();
    auto view = scene.Registry().view<const NameComponent>();
    for (auto e : view) out.push_back(ctx.Handle(e));
    return out;
}

Result<EntityHandle> InstantiatePrefab(ApiContext& ctx, const std::string& prefabPath) {
    if (VoidResult p = ctx.RequirePermission(Permission::CreateEntities); !p) {
        return Result<EntityHandle>::Fail(p.GetError().status, p.GetError().message);
    }
    if (VoidResult t = ctx.RequireOwnerThread(); !t) {
        return Result<EntityHandle>::Fail(t.GetError().status, t.GetError().message);
    }
    AssetRegistry* registry = ctx.Assets();
    if (registry == nullptr) {
        return Result<EntityHandle>::Fail(Status::MissingDependency,
                                          "Prefab instantiation needs a bound asset registry");
    }
    // Resolve the prefab asset by display path (package path or name match).
    const AssetData* asset = nullptr;
    for (const AssetData* candidate : registry->FilterByType(AssetType::Prefab)) {
        if (candidate == nullptr) continue;
        if (registry->DisplayPathFor(candidate->packagePath) == prefabPath ||
            candidate->packagePath.string() == prefabPath ||
            candidate->assetName == prefabPath) {
            asset = candidate;
            break;
        }
    }
    if (asset == nullptr) {
        return Result<EntityHandle>::Fail(Status::NotFound,
                                          "No prefab asset matching '" + prefabPath + "'");
    }
    std::string error;
    std::optional<PrefabAsset> prefab = LoadPrefab(asset->packagePath, &error);
    if (!prefab) {
        return Result<EntityHandle>::Fail(Status::InvalidAsset,
                                          "Failed to load prefab: " + error);
    }
    const AssetId id = asset->id;
    const Entity root = Luma::InstantiatePrefab(ctx.GetScene(), *prefab, id, prefabPath,
                                                Math::Vec3{0.0f, 0.0f, 0.0f});
    if (root == kNullEntity) {
        return Result<EntityHandle>::Fail(Status::ExecutionFailure, "Prefab produced no entity");
    }
    return ctx.Handle(root);
}

}  // namespace Luma::API::SceneApi
