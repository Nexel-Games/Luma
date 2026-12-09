#pragma once

#include <vector>

#include "Luma/RHI/Renderer.h"
#include "Luma/SceneRender/MaterialSceneBridge.h"

// Builds the RHI SceneView for a running game scene, with no editor state:
// mesh instances via the MaterialSceneBridge, plus the sun / punctual lights,
// the physical sky, image-based lighting and height fog read from the scene's
// EnvironmentComponent / LightComponent / VolumetricFogComponent. The camera is
// applied separately (the deferred view), so this is shared by the editor's
// Play view and the standalone runtime host.

namespace Luma {
class Scene;
class SceneRenderer;
namespace Material { class MaterialLibrary; }
class AssetRegistry;
}  // namespace Luma

namespace Luma::SceneRender {

// Syncs residency and fills `out`. `instances` and `lights` are scratch storage
// the caller owns; `out` points into them, so keep them alive until after the
// RenderScene call that consumes `out`. View/projection are left at defaults for
// the caller's camera step to set.
void BuildRuntimeSceneView(const Scene& scene, MaterialSceneBridge& bridge,
                           SceneRenderer& renderer, Material::MaterialLibrary& library,
                           const AssetRegistry* assets,
                           std::vector<SceneInstance>& instances,
                           std::vector<SceneLight>& lights, SceneView& out);

}  // namespace Luma::SceneRender
