#include "Luma/API/Context.h"

#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>

namespace Luma::API {
namespace {

// Process-wide identity for live scenes. Maps a scene pointer to a unique id so
// entity handles can be validated for scene ownership. Ids are never reused
// within a process run; a scene's id is released when it is destroyed.
struct SceneIdTable {
    std::mutex mutex;
    std::unordered_map<const Scene*, u64> ids;
    std::atomic<u64> next{1};
};

SceneIdTable& Table() {
    static SceneIdTable table;
    return table;
}

}  // namespace

SceneHandle RegisterScene(const Scene& scene) {
    SceneIdTable& table = Table();
    std::lock_guard<std::mutex> lock(table.mutex);
    auto it = table.ids.find(&scene);
    if (it != table.ids.end()) return SceneHandle{it->second};
    const u64 id = table.next.fetch_add(1);
    table.ids.emplace(&scene, id);
    return SceneHandle{id};
}

void ReleaseScene(const Scene& scene) {
    SceneIdTable& table = Table();
    std::lock_guard<std::mutex> lock(table.mutex);
    table.ids.erase(&scene);
}

ApiContext::ApiContext(Scene& scene, Environment env, u32 permissions)
    : m_scene(&scene),
      m_sceneId(RegisterScene(scene).id),
      m_env(env),
      m_permissions(permissions),
      m_owner(std::this_thread::get_id()) {}

VoidResult ApiContext::RequirePermission(Permission p) const {
    if (HasPermission(p)) return {};
    return VoidResult::Fail(Status::PermissionDenied, "The context lacks the required permission");
}

VoidResult ApiContext::RequireOwnerThread() const {
    if (std::this_thread::get_id() == m_owner) return {};
    return VoidResult::Fail(Status::WrongThread,
                            "This operation must run on the context's owning thread");
}

EntityHandle ApiContext::Handle(Entity entity) const noexcept {
    if (entity == kNullEntity) return EntityHandle::Invalid();
    return EntityHandle{m_sceneId, static_cast<u32>(entt::to_integral(entity))};
}

Entity ApiContext::Resolve(EntityHandle handle) const noexcept {
    if (handle.scene == 0 || handle.scene != m_sceneId) return kNullEntity;
    if (handle.entity == kNullEntityBits) return kNullEntity;
    const Entity entity = static_cast<Entity>(handle.entity);
    return m_scene->IsValid(entity) ? entity : kNullEntity;
}

bool ApiContext::IsValid(EntityHandle handle) const noexcept {
    return Resolve(handle) != kNullEntity;
}

Result<Entity> ApiContext::Require(EntityHandle handle) const {
    const Entity entity = Resolve(handle);
    if (entity == kNullEntity) {
        return Result<Entity>::Fail(Status::InvalidEntity,
                                    "Entity handle does not resolve to a live entity in this scene");
    }
    return entity;
}

}  // namespace Luma::API
