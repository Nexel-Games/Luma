#include "Luma/CRXSH/Engine/DeformableRenderBridge.h"

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/RHI/SceneRenderer.h"  // SceneRenderer, MeshData, SceneInstance (via Renderer.h)
#include "Luma/Scene/Scene.h"

namespace Luma {

namespace {

// A stable-per-session mesh key for a deformable. `kind` separates cloth (0)
// from soft bodies (1); `generation` makes keys unique across Play sessions so
// a reused entity id does not collide with a released mesh's cache entry.
std::uint64_t MeshKey(std::uint32_t generation, std::uint32_t entity, std::uint32_t kind) {
    return 0xCF00'0000'0000'0000ull | (static_cast<std::uint64_t>(generation) << 34) |
           (static_cast<std::uint64_t>(entity) << 1) | kind;
}

void AppendInstance(std::vector<SceneInstance>& instances, MeshHandle mesh) {
    SceneInstance inst;
    inst.model = Math::Mat4::Identity();  // simulated vertices are world-space
    inst.mesh = mesh;
    inst.sectionCount = 1;  // one section, Default Material (slot 0 = kDefaultMaterialHandle)
    instances.push_back(std::move(inst));
}

}  // namespace

void CrxshDeformableRenderer::Sync(Scene& scene, SceneRenderer& renderer,
                                   std::vector<SceneInstance>& instances) {
    PhysicsSceneSystem* sys = ActivePhysicsSystem(scene);
    if (!sys) return;

    entt::registry& reg = scene.Registry();
    MeshData mesh;

    for (entt::entity e : reg.view<ClothComponent>()) {
        if (!sys->GetClothRenderMesh(scene, e, mesh)) continue;
        const std::uint32_t key = static_cast<std::uint32_t>(e);
        auto it = m_cloth.find(key);
        MeshHandle handle = kInvalidHandle;
        if (it != m_cloth.end()) {
            handle = it->second;
            renderer.UpdateDynamicMesh(handle, mesh);
        } else {
            handle = renderer.UploadMesh(MeshKey(m_generation, key, 0), mesh);
            if (handle != kInvalidHandle) m_cloth.emplace(key, handle);
        }
        if (handle != kInvalidHandle) AppendInstance(instances, handle);
    }

    for (entt::entity e : reg.view<SoftBodyComponent>()) {
        if (!sys->GetSoftBodyRenderMesh(scene, e, mesh)) continue;
        const std::uint32_t key = static_cast<std::uint32_t>(e);
        auto it = m_soft.find(key);
        MeshHandle handle = kInvalidHandle;
        if (it != m_soft.end()) {
            handle = it->second;
            renderer.UpdateDynamicMesh(handle, mesh);
        } else {
            handle = renderer.UploadMesh(MeshKey(m_generation, key, 1), mesh);
            if (handle != kInvalidHandle) m_soft.emplace(key, handle);
        }
        if (handle != kInvalidHandle) AppendInstance(instances, handle);
    }
}

void CrxshDeformableRenderer::Clear(SceneRenderer& renderer) {
    for (auto& [entity, handle] : m_cloth) renderer.ReleaseMesh(handle);
    for (auto& [entity, handle] : m_soft) renderer.ReleaseMesh(handle);
    m_cloth.clear();
    m_soft.clear();
    ++m_generation;
}

}  // namespace Luma
