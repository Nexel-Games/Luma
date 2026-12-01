#pragma once

#include <string>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"

// Scene API — real operations on the active scene, backed by Luma::Scene. No
// separate scene-management system is introduced; these wrap the existing ECS
// world and hierarchy services.

namespace Luma::API::SceneApi {

// Identity of the context's scene.
SceneHandle Active(const ApiContext& ctx);
Result<std::string> Name(const ApiContext& ctx);  // not yet named by the engine -> ""
bool IsValid(const ApiContext& ctx);
usize EntityCount(const ApiContext& ctx);

// Entity lifecycle.
Result<EntityHandle> CreateEntity(ApiContext& ctx, const std::string& name);
VoidResult DestroyEntity(ApiContext& ctx, EntityHandle entity);

// Lookup. FindById resolves a handle's raw id; FindByName returns every entity
// whose NameComponent matches (case-sensitive), in registry order.
Result<EntityHandle> FindById(const ApiContext& ctx, u64 rawId);
std::vector<EntityHandle> FindByName(const ApiContext& ctx, const std::string& name);

// Root entities (no live hierarchy parent), in registry order.
std::vector<EntityHandle> RootEntities(const ApiContext& ctx);
// Every entity in the scene, in registry order.
std::vector<EntityHandle> AllEntities(const ApiContext& ctx);

// Instantiates a prefab asset (by virtual path) into the scene, returning the
// new root entity. Requires a bound Material library + asset paths via the
// existing prefab service.
Result<EntityHandle> InstantiatePrefab(ApiContext& ctx, const std::string& prefabPath);

}  // namespace Luma::API::SceneApi
