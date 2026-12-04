#pragma once

#include <cstdint>
#include <functional>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/RHI/MaterialGpuDesc.h"
#include "Luma/Scene/Scene.h"

namespace Luma {
class SceneRenderer;
struct SceneInstance;
}  // namespace Luma

namespace Luma::Waterscape {

/// Generates and updates dynamic GPU water-surface meshes for WaterBodyComponent
/// entities (grids for Ocean/Lake/Pond/Custom/Volume, spline ribbons for Rivers)
/// using Gerstner waves and active shallow-water ripple heightfields.
class WaterRenderBridge {
public:
    using MaterialResolver = std::function<MaterialHandle(std::string_view)>;

    void Sync(Scene& scene, SceneRenderer& renderer, std::vector<SceneInstance>& instances,
              f64 timeSeconds, Entity selectedEntity = kNullEntity,
              const MaterialResolver& resolveMaterial = {});

    void Clear(SceneRenderer& renderer);

    usize UploadedMeshCount() const { return m_meshes.size(); }

private:
    std::unordered_map<std::uint32_t, MeshHandle> m_meshes;
    std::uint32_t m_generation = 0;
};

}  // namespace Luma::Waterscape
