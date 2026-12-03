#pragma once

#include <string>

// EnTT storage is keyed by type_hash (pretty-function hash), not the
// sequential type_index. That hash is stable across DLLs when every module is
// built with the same MSVC /FUNCSIG settings (see docs/plugins/binary-compatibility.md).
#include <entt/entt.hpp>

#include "Luma/Core/Types.h"
#include "Luma/Scene/Components.h"

// Luma::Scene - the world's entity registry, backed by EnTT. Owns entities and
// their components; systems (rendering, physics, ...) iterate views over it.

namespace Luma {

using Entity = entt::entity;
inline constexpr Entity kNullEntity = entt::null;

// Scene-local actors have persistent identities distinct from EnTT handles.
// Reuse the 128-bit representation, not the asset key namespace.
struct SceneEntityIdentity {
    AssetId id;
};

class Scene {
public:
    // Creates an entity with a Name + Transform and returns its handle.
    Entity CreateEntity(const std::string& name);
    void DestroyEntity(Entity entity);
    // Creates a new entity carrying a copy of every component on `source`
    // (type-erased, so components added later are copied too). The caller
    // renames the copy. Returns kNullEntity when `source` is invalid.
    Entity DuplicateEntity(Entity source);
    bool IsValid(Entity entity) const { return m_registry.valid(entity); }

    AssetId PersistentId(Entity entity) const;
    Entity FindByPersistentId(const AssetId& id) const;
    // Explicit opt-in for older scenes. Persist with an ordinary scene save
    // before exporting any reference to a newly assigned identity.
    void AssignMissingPersistentIds();

    entt::registry& Registry() { return m_registry; }
    const entt::registry& Registry() const { return m_registry; }

    usize EntityCount() const {
        return m_registry.view<const NameComponent>().size();
    }

    // `base` when that name is free; otherwise "base 1", "base 2", ...
    std::string UniqueEntityName(const std::string& base) const;

private:
    entt::registry m_registry;
};

}  // namespace Luma
