#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "Luma/RHI/MaterialGpuDesc.h"  // MeshHandle

// Bridges CRXSH deformables (cloth, soft bodies) to the renderer each frame.
//
// A deformable's surface changes every step, so it cannot be a cached static
// mesh. This helper uploads a dynamic mesh per deformable entity once, then
// rewrites it each frame with the simulated surface via
// SceneRenderer::UpdateDynamicMesh, and appends a draw instance (identity model:
// the simulated vertices are already world-space).
//
// The editor/runtime owns one of these and calls Sync() after BuildInstances
// during Play, and Clear() when Play stops.

namespace Luma {

class Scene;
class SceneRenderer;
struct SceneInstance;

class CrxshDeformableRenderer {
public:
    // Appends one draw instance per active cloth / soft body in `scene`,
    // uploading or updating its dynamic mesh. No-op if the scene has no active
    // physics session. Main-thread only.
    void Sync(Scene& scene, SceneRenderer& renderer, std::vector<SceneInstance>& instances);

    // Releases every uploaded dynamic mesh (call when Play stops / the scene
    // changes). Safe to call repeatedly.
    void Clear(SceneRenderer& renderer);

    usize UploadedMeshCount() const { return m_cloth.size() + m_soft.size(); }

private:
    std::unordered_map<std::uint32_t, MeshHandle> m_cloth;  // entity -> dynamic mesh
    std::unordered_map<std::uint32_t, MeshHandle> m_soft;
    std::uint32_t m_generation = 0;  // bumped on Clear so a new session gets fresh keys
};

}  // namespace Luma
