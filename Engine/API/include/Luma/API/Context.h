#pragma once

#include <thread>

#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"
#include "Luma/Scene/Scene.h"

// The runtime execution context. Every API call runs against an ApiContext,
// which names the scene it may touch, the execution environment, the caller's
// permissions, the owning thread for mutations, and the frame timing. There is
// deliberately no global "current world": a gameplay call on a Play Mode scene
// cannot reach the authored editor scene because the two have different
// contexts (and different scene ids, so their handles do not cross).

namespace Luma {
class Project;
class AssetRegistry;
namespace Material { class MaterialLibrary; }
namespace Jobs { class JobSystem; }
}  // namespace Luma

namespace Luma::API {

enum class Environment : u8 {
    EditorAuthoring,  // the authored scene open in the editor
    PlayInEditor,     // a Play Mode copy simulating inside the editor
    Standalone,       // a shipped game runtime
    EditorOnly,       // editor tooling; no gameplay simulation
};

const char* ToString(Environment env) noexcept;

// Capability flags gating what a context may do. A binding is handed a context
// with only the permissions its execution environment allows.
enum class Permission : u32 {
    None = 0,
    ReadScene = 1u << 0,
    CreateEntities = 1u << 1,
    DestroyEntities = 1u << 2,
    ReadComponents = 1u << 3,
    WriteComponents = 1u << 4,
    ReadAssets = 1u << 5,
    LoadAssets = 1u << 6,
    Logging = 1u << 7,
    Events = 1u << 8,
    All = 0xFFFFFFFFu,
};

constexpr u32 operator|(Permission a, Permission b) {
    return static_cast<u32>(a) | static_cast<u32>(b);
}
constexpr u32 operator|(u32 a, Permission b) { return a | static_cast<u32>(b); }

// Frame timing supplied by the host loop each tick. The API never fabricates
// these; it reports exactly what the runtime provides.
struct TimeState {
    f64 deltaTime = 0.0;          // scaled frame delta (seconds)
    f64 unscaledDeltaTime = 0.0;  // real frame delta, ignoring timeScale
    f64 elapsedTime = 0.0;        // scaled time since play began
    u64 frameCount = 0;
    f64 fixedDeltaTime = 1.0 / 60.0;  // simulation fixed step
    f64 timeScale = 1.0;
};

// Assigns/looks up the stable id of a live Scene, so entity handles can be
// validated for scene ownership. Ids are unique per live scene within a
// process. Release a scene's id when it is destroyed.
SceneHandle RegisterScene(const Scene& scene);
void ReleaseScene(const Scene& scene);

class ApiContext {
public:
    ApiContext(Scene& scene, Environment env, u32 permissions = static_cast<u32>(Permission::All));

    // --- service binding (optional; some APIs require them) ---
    ApiContext& SetAssetRegistry(AssetRegistry* registry) { m_assets = registry; return *this; }
    ApiContext& SetMaterialLibrary(Material::MaterialLibrary* lib) { m_materials = lib; return *this; }
    ApiContext& SetJobSystem(Jobs::JobSystem* jobs) { m_jobs = jobs; return *this; }
    ApiContext& SetProject(const Project* project) { m_project = project; return *this; }
    ApiContext& SetEntityContext(EntityHandle entity) { m_entityContext = entity; return *this; }
    ApiContext& SetTime(const TimeState& time) { m_time = time; return *this; }

    // --- identity / environment ---
    SceneHandle GetSceneHandle() const noexcept { return SceneHandle{m_sceneId}; }
    Scene& GetScene() noexcept { return *m_scene; }
    const Scene& GetScene() const noexcept { return *m_scene; }
    Environment GetEnvironment() const noexcept { return m_env; }
    bool IsRuntime() const noexcept {
        return m_env == Environment::PlayInEditor || m_env == Environment::Standalone;
    }
    bool IsEditorScene() const noexcept {
        return m_env == Environment::EditorAuthoring || m_env == Environment::EditorOnly;
    }

    // --- timing ---
    TimeState& Time() noexcept { return m_time; }
    const TimeState& Time() const noexcept { return m_time; }

    // --- services ---
    AssetRegistry* Assets() const noexcept { return m_assets; }
    Material::MaterialLibrary* Materials() const noexcept { return m_materials; }
    Jobs::JobSystem* Jobs() const noexcept { return m_jobs; }
    const Project* GetProject() const noexcept { return m_project; }
    EntityHandle EntityContext() const noexcept { return m_entityContext; }

    // --- permissions & threading ---
    bool HasPermission(Permission p) const noexcept {
        return (m_permissions & static_cast<u32>(p)) != 0;
    }
    VoidResult RequirePermission(Permission p) const;
    // Mutations must run on the thread that owns the context (the ECS/renderer
    // thread). Reject a call from any other thread.
    VoidResult RequireOwnerThread() const;
    std::thread::id OwnerThread() const noexcept { return m_owner; }

    // --- entity handle resolution ---
    EntityHandle Handle(Entity entity) const noexcept;
    bool IsValid(EntityHandle handle) const noexcept;
    // kNullEntity when the handle is invalid for this context's scene.
    Entity Resolve(EntityHandle handle) const noexcept;
    // Error (InvalidEntity) when the handle does not resolve to a live entity.
    Result<Entity> Require(EntityHandle handle) const;

private:
    Scene* m_scene;
    u64 m_sceneId;
    Environment m_env;
    u32 m_permissions;
    std::thread::id m_owner;
    TimeState m_time;
    AssetRegistry* m_assets = nullptr;
    Material::MaterialLibrary* m_materials = nullptr;
    Jobs::JobSystem* m_jobs = nullptr;
    const Project* m_project = nullptr;
    EntityHandle m_entityContext;
};

}  // namespace Luma::API
