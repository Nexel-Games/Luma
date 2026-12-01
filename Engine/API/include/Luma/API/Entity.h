#pragma once

#include <string>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"

// Entity API — identity, naming, hierarchy and component queries on ECS
// entities. Hierarchy operations use the engine's world-space Hierarchy system
// (reparenting never moves an actor); cross-scene parenting and cycles are
// rejected.

namespace Luma::API::EntityApi {

Result<EntityHandle> Create(ApiContext& ctx, const std::string& name);
VoidResult Destroy(ApiContext& ctx, EntityHandle entity);
// Deep copy of the entity's subtree (new ids), returning the copy's root.
Result<EntityHandle> Duplicate(ApiContext& ctx, EntityHandle entity);

bool IsValid(const ApiContext& ctx, EntityHandle entity);
Result<std::string> GetName(const ApiContext& ctx, EntityHandle entity);
VoidResult SetName(ApiContext& ctx, EntityHandle entity, const std::string& name);
// The raw ECS id (index+version bits) — stable while the entity lives.
Result<u64> GetId(const ApiContext& ctx, EntityHandle entity);

// Hierarchy.
Result<EntityHandle> GetParent(const ApiContext& ctx, EntityHandle entity);  // null handle if root
VoidResult SetParent(ApiContext& ctx, EntityHandle child, EntityHandle parent);
VoidResult RemoveParent(ApiContext& ctx, EntityHandle entity);
std::vector<EntityHandle> GetChildren(const ApiContext& ctx, EntityHandle entity);
std::vector<EntityHandle> GetDescendants(const ApiContext& ctx, EntityHandle entity);
Result<bool> IsDescendantOf(const ApiContext& ctx, EntityHandle ancestor, EntityHandle entity);

// Activation state is modelled by the editor hide flag (the only engine-level
// enable/disable on an entity). Active == not hidden.
Result<bool> IsActive(const ApiContext& ctx, EntityHandle entity);
VoidResult SetActive(ApiContext& ctx, EntityHandle entity, bool active);

// Component presence (by registry id, e.g. "Transform", "Light").
Result<bool> HasComponent(const ApiContext& ctx, EntityHandle entity, const std::string& type);
std::vector<std::string> ComponentTypes(const ApiContext& ctx, EntityHandle entity);

}  // namespace Luma::API::EntityApi
