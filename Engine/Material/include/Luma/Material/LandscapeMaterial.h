#pragma once

#include <array>
#include <optional>
#include <string>

#include "Luma/Material/GraphAssets.h"
#include "Luma/Math/Math.h"

// Builds a ready-to-use landscape material graph (Unreal's "auto landscape
// material" pattern) from up to four layers:
//
//   Landscape Layer Coords ──► per-layer Texture Sample (Base Color / Normal)
//   Landscape Auto Layer Weights (height + slope rules) ──► Landscape Layer
//   Blend nodes for Base Color, Normal and Roughness ──► Material Output
//
// Layer 0 is the base (e.g. Grass) and fills whatever the other layers leave;
// layers 1..3 cover it where their height / slope rules pass (Rock on steep
// slopes, Snow on peaks). A layer without a Base Color texture uses its tint
// alone, so the material shows the blend before any texture is assigned.
// The result is an ordinary graph material: it opens and edits in the
// Material Editor like any other.

namespace Luma::Material {

// Per-layer override for a material-wide sampling feature (triplanar, distance
// tiling). `Inherit` follows the material default; `On`/`Off` force it for this
// layer only, so a landscape can mix (e.g. triplanar cliffs, planar grass).
enum class LayerFeature : u8 { Inherit = 0, Off = 1, On = 2 };

inline bool ResolveLayerFeature(LayerFeature f, bool materialDefault) {
    return f == LayerFeature::On ? true : f == LayerFeature::Off ? false : materialDefault;
}

// Per-layer numeric override (sharpness / macro scale / fade): 0 means "inherit
// the material default", any positive value overrides it for this layer.
inline f32 ResolveLayerValue(f32 layerValue, f32 materialDefault) {
    return layerValue > 0.0f ? layerValue : materialDefault;
}

struct LandscapeMaterialLayer {
    std::string name = "Layer";
    bool enabled = true;
    Math::Vec3 tint{1.0f, 1.0f, 1.0f};
    std::string baseColorTexture;  // virtual path, "" = tint only
    std::string normalTexture;     // virtual path, "" = flat
    std::string heightTexture;     // virtual path for height-based blending, "" = use base colour luminance
    f32 roughness = 0.85f;
    // Per-layer overrides of the material's triplanar / distance-tiling defaults
    // (the two are independent: a layer may have either, both or neither). The
    // numeric overrides are 0 = inherit the material default (see
    // ResolveLayerValue), so an untouched layer tracks the material knobs.
    LayerFeature triplanar = LayerFeature::Inherit;
    LayerFeature distanceTiling = LayerFeature::Inherit;
    f32 triplanarSharpness = 0.0f;    // 0 = inherit material triplanarSharpness
    f32 distanceTilingScale = 0.0f;   // 0 = inherit material distanceTilingScale
    f32 distanceTilingFade = 0.0f;    // 0 = inherit material distanceTilingFade
    // Biome B look for this layer (used when the material's biome mask is on):
    // the layer cross-fades from its A tint/texture to these across the biome
    // border. biomeBaseColorB "" = keep the A base colour (tint still varies).
    Math::Vec3 biomeTintB{1.0f, 1.0f, 1.0f};
    std::string biomeBaseColorB;
    // Rules (layers 1..3; ignored on layer 0, which is the base).
    bool heightRule = false;
    f32 heightMin = 0.0f, heightMax = 0.0f, heightBlend = 8.0f;
    bool slopeRule = false;
    f32 slopeMin = 0.0f, slopeMax = 90.0f, slopeBlend = 6.0f;
    // Curvature rule: cover this layer by surface concavity/convexity in [-1, 1]
    // (-1 = deep valley/crevice, 0 = flat, +1 = sharp ridge), so e.g. dirt
    // collects in concave hollows and wear shows on convex edges.
    bool curvatureRule = false;
    f32 curvatureMin = -1.0f, curvatureMax = 0.0f, curvatureBlend = 0.3f;
};

struct LandscapeMaterialSpec {
    std::string name = "M_Landscape";
    f32 mappingScale = 4.0f;  // world metres per texture tile
    // Material defaults for the per-layer sampling features (a layer whose
    // override is Inherit uses these). World-space triplanar projection samples
    // textures on the three axis planes and blends by the surface normal, so
    // they do not stretch on steep slopes and cliffs; `triplanarSharpness`
    // biases the blend toward the dominant axis (higher = less overlap).
    bool triplanar = false;
    f32 triplanarSharpness = 4.0f;
    // Distance macro tiling (independent of triplanar; applies to colour): at
    // distance, cross-fade to a tiling `distanceTilingScale`x larger to hide the
    // texture's repeat.
    bool distanceTiling = false;
    f32 distanceTilingScale = 8.0f;
    f32 distanceTilingFade = 1500.0f;  // metres where the macro tiling fully takes over
    // Height-based blending: interlock layer boundaries by each texture's own
    // height (its height map, or base-colour luminance) instead of a linear
    // fade, so e.g. dirt settles into the crevices of rock. `heightBlendContrast`
    // is the transition width (smaller = sharper interlock).
    bool heightBlend = false;
    f32 heightBlendContrast = 0.2f;
    // Biome masking: a large-scale world-space mask selects between each layer's
    // A look and its Biome B look, so one landscape carries several biomes with
    // smooth borders. `biomeScale` is the region size (metres); `biomeContrast`
    // sharpens the border (1 = soft gradient).
    bool biomes = false;
    f32 biomeScale = 200.0f;
    f32 biomeContrast = 1.0f;
    std::array<LandscapeMaterialLayer, 4> layers;
};

// Grass base, Rock on slopes over ~32 degrees, Snow above `snowHeight`
// metres; layer 3 disabled.
LandscapeMaterialSpec DefaultLandscapeMaterialSpec(f32 snowHeight = 60.0f);

GraphMaterial BuildLandscapeMaterial(const LandscapeMaterialSpec& spec);

// --- Asset blending: landscape height cache -------------------------------------
// Reserved virtual path the engine registers the runtime landscape height-cache
// texture under, so an asset material's Landscape Height Sample node resolves to
// it. Not a file on disk.
inline constexpr const char* kLandscapeHeightCachePath = "/Engine/Landscape/HeightCache";

// World mapping + decode for the Landscape Height Sample node, derived from a
// landscape's placement and height range. The height texture is the terrain's
// u16 field uploaded verbatim as R16 (samples as stored/65535); TerrainData
// decodes worldY = ((raw - 32768)/32768) * heightScale, so with stored = raw/65535:
// heightBase = -heightScale and heightRange = heightScale * 65535/32768.
struct LandscapeHeightCacheParams {
    f32 originX = 0.0f, originZ = 0.0f;  // world XZ of the cache's min corner
    f32 sizeX = 1.0f, sizeZ = 1.0f;      // world extent the cache covers
    f32 heightBase = 0.0f, heightRange = 256.0f;
};
LandscapeHeightCacheParams MakeLandscapeHeightCacheParams(f32 originX, f32 originZ, f32 extentX,
                                                          f32 extentZ, f32 heightScale);

// Per-mesh asset-blend settings (mirrors MeshRendererComponent's fields; kept in
// the Material module so the graph transform does not depend on the Scene).
struct AssetBlendSettings {
    f32 distance = 0.75f, strength = 0.76f, falloff = 2.0f;
    bool baseColor = true, roughness = true;
    Math::Vec3 terrainColor{0.45f, 0.38f, 0.30f};
};

// Rewrites `material` in place so its Base Color (and Roughness) outputs are
// blended toward the landscape at the ground contact, using the height cache:
// Landscape Height Sample -> Contact Mask -> Asset Blend. The editor compiles
// this wrapped variant for a mesh with asset blending enabled; the contact mask
// is world-space, so one variant is correct for every instance.
//
// `terrain` (optional) is the landscape's material spec: when given, the base
// blends toward the landscape's *evaluated* surface (dirt on flats, rock on
// cliffs, snow on peaks) built from the spec's layers and driven by the terrain's
// own height and normal from the height cache; when null, toward
// `settings.terrainColor`.
void WrapMaterialWithAssetBlend(GraphMaterial& material, const AssetBlendSettings& settings,
                                const LandscapeHeightCacheParams& cache, const std::string& heightCachePath,
                                const LandscapeMaterialSpec* terrain);

// The spec a material built by BuildLandscapeMaterial was made from (layer
// names, tints, textures, roughness and rules), so an existing landscape
// material can be edited and rebuilt. nullopt when `material` is not one.
std::optional<LandscapeMaterialSpec> ReadLandscapeMaterialSpec(const GraphMaterial& material);

}  // namespace Luma::Material
