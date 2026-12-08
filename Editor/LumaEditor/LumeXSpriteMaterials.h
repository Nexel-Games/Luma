#pragma once

#include <unordered_map>
#include <vector>

#include "Luma/Asset/AssetRegistry.h"
#include "Luma/SceneRender/MaterialSceneBridge.h"
#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/RHI/Renderer.h"

namespace Luma::Editor {

// One frame's sprite shading table: each LumeX emitter that draws sprites gets
// one LumeXSpriteMaterial (its sheet + normal map uploaded through the bridge,
// lighting / soft-fade / erosion settings), referenced by index from its
// sprites. Used by the level viewport and the LumeX editor preview.
class LumeXSpriteMaterialTable {
public:
    void Clear() {
        m_materials.clear();
        m_byEmitter.clear();
    }

    // Index of `emitter`'s entry in Materials(), created on first use this frame.
    u32 IndexFor(const LumeX::LumeXEmitterAsset& emitter, MaterialHandle material,
                 SceneRender::MaterialSceneBridge& bridge, SceneRenderer& renderer, const AssetPathResolver& paths);

    const std::vector<LumeXSpriteMaterial>& Materials() const { return m_materials; }

private:
    std::vector<LumeXSpriteMaterial> m_materials;
    std::unordered_map<const LumeX::LumeXEmitterAsset*, u32> m_byEmitter;
};

}  // namespace Luma::Editor
