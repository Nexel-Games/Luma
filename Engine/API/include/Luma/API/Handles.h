#pragma once

#include "Luma/Asset/AssetId.h"
#include "Luma/Core/Types.h"

// Gameplay-facing handles. These are plain value types safe to copy and to pass
// across a scripting boundary: they hold no raw engine pointers, only stable
// identifiers. A handle is resolved (and revalidated) through an ApiContext on
// every use, so a destroyed or recycled target is detected deterministically.

namespace Luma::API {

// Raw bits of a null ECS entity (EnTT's entt::null for a 32-bit id_type). An
// EntityHandle carrying this never resolves.
inline constexpr u32 kNullEntityBits = 0xFFFFFFFFu;

// Identifies a scene instance. Assigned by the API when an ApiContext is bound
// to a Scene; 0 means "no scene". Two handles comparing equal refer to the same
// live scene; a destroyed scene's id is never reused within a process.
struct SceneHandle {
    u64 id = 0;

    bool IsValid() const noexcept { return id != 0; }
    bool operator==(const SceneHandle& o) const noexcept { return id == o.id; }
    bool operator!=(const SceneHandle& o) const noexcept { return id != o.id; }
};

// A safe reference to an entity: the owning scene's id plus the raw ECS entity
// bits (index + version). The version makes a recycled index resolve as stale,
// so an old handle never silently binds to an unrelated new entity.
struct EntityHandle {
    u64 scene = 0;
    u32 entity = kNullEntityBits;

    static EntityHandle Invalid() noexcept { return EntityHandle{}; }

    // Structurally null (no scene or the null entity). Liveness is a separate
    // question answered by ApiContext::IsValid.
    bool IsNull() const noexcept { return scene == 0 || entity == kNullEntityBits; }

    bool operator==(const EntityHandle& o) const noexcept {
        return scene == o.scene && entity == o.entity;
    }
    bool operator!=(const EntityHandle& o) const noexcept { return !(*this == o); }
};

// A reference to one component on one entity, keyed by the component type's
// stable hashed id. Stores no pointer, so it stays safe after the component is
// removed, the entity is destroyed, or the scene is replaced: each is detected
// when the handle is resolved.
struct ComponentHandle {
    EntityHandle owner;
    u64 type = 0;  // HashComponentType(id); 0 = invalid

    bool IsNull() const noexcept { return type == 0 || owner.IsNull(); }
    bool operator==(const ComponentHandle& o) const noexcept {
        return owner == o.owner && type == o.type;
    }
    bool operator!=(const ComponentHandle& o) const noexcept { return !(*this == o); }
};

// A reference to a project asset, by its content-addressed AssetId. Validity is
// resolved against the Asset Registry; loaded-resource state is tracked
// separately by the Asset API's ResourceRequest.
struct AssetHandle {
    AssetId id;

    bool IsNull() const noexcept { return !id.IsValid(); }
    bool operator==(const AssetHandle& o) const noexcept { return id == o.id; }
    bool operator!=(const AssetHandle& o) const noexcept { return !(id == o.id); }
};

// Stable 64-bit hash of a component type's registry id ("Transform", "Light").
// FNV-1a; independent of memory addresses so it is reproducible across runs.
constexpr u64 HashComponentType(std::string_view id) noexcept {
    u64 hash = 1469598103934665603ull;
    for (char c : id) {
        hash ^= static_cast<u64>(static_cast<unsigned char>(c));
        hash *= 1099511628211ull;
    }
    return hash;
}

}  // namespace Luma::API
