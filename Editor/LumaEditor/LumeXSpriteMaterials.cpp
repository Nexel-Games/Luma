#include "LumeXSpriteMaterials.h"

namespace Luma::Editor {

u32 LumeXSpriteMaterialTable::IndexFor(const LumeX::LumeXEmitterAsset& emitter, MaterialHandle material,
                                       SceneRender::MaterialSceneBridge& bridge, SceneRenderer& renderer,
                                       const AssetPathResolver& paths) {
    const auto [it, inserted] = m_byEmitter.try_emplace(&emitter, static_cast<u32>(m_materials.size()));
    if (!inserted) return it->second;

    LumeXSpriteMaterial m;
    m.material = material;
    if (!emitter.spriteTexturePath.empty())
        m.colorTexture = bridge.EnsureTexture(emitter.spriteTexturePath, renderer, paths, &m.colorSRGB);
    if (!emitter.spriteNormalPath.empty())
        m.normalTexture = bridge.EnsureTexture(emitter.spriteNormalPath, renderer, paths);
    m.lit = emitter.spriteLighting == LumeX::SpriteLighting::Lit;
    m.additive = emitter.spriteBlend == LumeX::SpriteBlend::Additive;
    m.frameBlend = emitter.spriteFrameBlend;
    m.normalStrength = emitter.spriteNormalStrength;
    m.translucency = emitter.spriteTranslucency;
    m.softFade = emitter.spriteSoftFade;
    m.erosion = emitter.spriteErosion;
    m.emissiveStrength = emitter.spriteEmissiveStrength;
    m.heatHaze = emitter.heatHazeStrength;
    m.heatHazeSpeed = emitter.heatHazeSpeed;
    m_materials.push_back(m);
    return it->second;
}

}  // namespace Luma::Editor
