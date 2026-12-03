#include "Luma/Scene/Scene.h"

#include <random>

namespace Luma {
namespace {

AssetId NewEntityId() {
    thread_local std::mt19937_64 rng = [] {
        std::random_device seed;
        std::seed_seq seq{seed(), seed(), seed(), seed(), seed(), seed(), seed(), seed()};
        return std::mt19937_64(seq);
    }();
    AssetId id;
    do {
        for (usize offset = 0; offset < sizeof(id.bytes); offset += sizeof(u64)) {
            const u64 word = rng();
            for (usize byteIndex = 0; byteIndex < sizeof(u64); ++byteIndex)
                id.bytes[offset + byteIndex] = static_cast<u8>(word >> (byteIndex * 8));
        }
    } while (!id.IsValid());
    return id;
}

}  // namespace

Entity Scene::CreateEntity(const std::string& name) {
    Entity e = m_registry.create();
    m_registry.emplace<NameComponent>(e, name);
    m_registry.emplace<TransformComponent>(e);
    m_registry.emplace<SceneEntityIdentity>(e, NewEntityId());
    return e;
}

void Scene::DestroyEntity(Entity entity) {
    if (m_registry.valid(entity)) m_registry.destroy(entity);
}

Entity Scene::DuplicateEntity(Entity source) {
    if (!m_registry.valid(source)) return kNullEntity;
    Entity copy = m_registry.create();
    for (auto [id, pool] : m_registry.storage()) {
        if (pool.contains(source) && !pool.contains(copy)) {
            pool.push(copy, pool.value(source));
        }
    }
    if (m_registry.all_of<NameComponent>(copy))
        m_registry.emplace_or_replace<SceneEntityIdentity>(copy, NewEntityId());
    return copy;
}

AssetId Scene::PersistentId(Entity entity) const {
    if (!m_registry.valid(entity)) return {};
    const auto* identity = m_registry.try_get<SceneEntityIdentity>(entity);
    return identity ? identity->id : AssetId{};
}

Entity Scene::FindByPersistentId(const AssetId& id) const {
    if (!id.IsValid()) return kNullEntity;
    const auto view = m_registry.view<const SceneEntityIdentity>();
    Entity result = kNullEntity;
    for (Entity entity : view) {
        if (view.get<const SceneEntityIdentity>(entity).id == id) {
            if (result != kNullEntity) return kNullEntity;  // never pick an ambiguous actor
            result = entity;
        }
    }
    return result;
}

void Scene::AssignMissingPersistentIds() {
    for (Entity entity : m_registry.view<const NameComponent>()) {
        if (!PersistentId(entity).IsValid())
            m_registry.emplace_or_replace<SceneEntityIdentity>(entity, NewEntityId());
    }
}

std::string Scene::UniqueEntityName(const std::string& base) const {
    auto view = m_registry.view<const NameComponent>();
    auto taken = [&view](const std::string& name) {
        for (Entity e : view) {
            if (view.get<const NameComponent>(e).name == name) return true;
        }
        return false;
    };
    if (!taken(base)) return base;
    int n = 1;
    while (taken(base + " " + std::to_string(n))) ++n;
    return base + " " + std::to_string(n);
}

}  // namespace Luma
