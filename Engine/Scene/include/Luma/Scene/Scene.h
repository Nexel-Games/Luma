#pragma once

#include <string>

// EnTT storage is keyed by type_hash (pretty-function hash), not the
// sequential type_index. That hash is stable across DLLs when every module is
// built with the same MSVC /FUNCSIG settings (see docs/plugins/binary-compatibility.md).
#include <entt/entt.hpp>

#include "Luma/Core/Types.h"
#include "Luma/Navigation/NavigationService.h"
#include "Luma/Scene/Components.h"

// Luma::Scene - the world's entity registry, backed by EnTT. Owns entities and
// their components; systems (rendering, physics, ...) iterate views over it.

namespace Luma {

using Entity = entt::entity;
inline constexpr Entity kNullEntity = entt::null;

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

    entt::registry& Registry() { return m_registry; }
    const entt::registry& Registry() const { return m_registry; }

    // Runtime-only derived navigation state. It is deliberately not serialized:
    // the authoring scene serializes volumes/components and every loaded or PIE
    // clone owns a fresh build result.
    Navigation::NavigationWorld& Navigation() noexcept { return m_navigation; }
    const Navigation::NavigationWorld& Navigation() const noexcept { return m_navigation; }

    usize EntityCount() const {
        return m_registry.view<const NameComponent>().size();
    }

    // `base` when that name is free; otherwise the next in its numbered family:
    // "base 1", "base 2", ... A base that already ends in " N" continues the
    // same family instead of chaining, so duplicating "Cube 1" yields "Cube 2"
    // (not "Cube 1 1"). Allocation is one past the highest existing suffix.
    std::string UniqueEntityName(const std::string& base) const;

private:
    entt::registry m_registry;
    Navigation::NavigationWorld m_navigation;
};

}  // namespace Luma
