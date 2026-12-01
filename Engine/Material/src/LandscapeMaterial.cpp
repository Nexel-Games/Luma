#include "Luma/Material/LandscapeMaterial.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

#include "Luma/MaterialGraph/ExpressionRegistry.h"

namespace Luma::Material {
namespace {

using MaterialGraph::Graph;
using MaterialGraph::NodeId;
using MaterialGraph::PropertyValue;

constexpr i64 kSamplerColor = 0, kSamplerNormal = 2, kSamplerHeight = 4;  // 4 = LinearGrayscale
constexpr u32 kPinRGB = 0;
constexpr u32 kBlendWeightsPin = 4;  // Landscape Layer Blend: Layer0..3, Weights

u32 OutputPin(std::string_view name) {
    const auto* d = MaterialGraph::ExpressionRegistry::Get().Find(Graph::kOutputType);
    if (d) {
        for (u32 i = 0; i < d->inputs.size(); ++i) {
            if (d->inputs[i].name == name) return i;
        }
    }
    return 0;
}

void Set(Graph& g, NodeId id, const std::string& key, PropertyValue value) {
    if (MaterialGraph::Node* n = g.Find(id)) n->properties[key] = std::move(value);
}

}  // namespace

LandscapeMaterialSpec DefaultLandscapeMaterialSpec(f32 snowHeight) {
    LandscapeMaterialSpec s;
    auto& grass = s.layers[0];
    grass.name = "Grass";
    grass.tint = {0.22f, 0.36f, 0.12f};
    grass.roughness = 0.9f;

    auto& rock = s.layers[1];
    rock.name = "Rock";
    rock.tint = {0.36f, 0.33f, 0.30f};
    rock.roughness = 0.8f;
    rock.slopeRule = true;
    rock.slopeMin = 32.0f;
    rock.slopeMax = 90.0f;
    rock.slopeBlend = 8.0f;

    auto& snow = s.layers[2];
    snow.name = "Snow";
    snow.tint = {0.92f, 0.94f, 0.97f};
    snow.roughness = 0.55f;
    snow.heightRule = true;
    snow.heightMin = snowHeight;
    snow.heightMax = 1.0e5f;
    snow.heightBlend = 10.0f;
    // Snow does not stick to cliffs.
    snow.slopeRule = true;
    snow.slopeMin = 0.0f;
    snow.slopeMax = 50.0f;
    snow.slopeBlend = 10.0f;

    // Fine scree on the peaks: rock showing through the snow where the summit
    // steepens, before it turns into bare cliff (Rock, where snow cannot stick).
    auto& scree = s.layers[3];
    scree.name = "Peak Rocks";
    scree.tint = {0.47f, 0.45f, 0.43f};
    scree.roughness = 0.75f;
    scree.heightRule = true;
    scree.heightMin = snowHeight * 0.9f;
    scree.heightMax = 1.0e5f;
    scree.heightBlend = 8.0f;
    scree.slopeRule = true;
    scree.slopeMin = 26.0f;
    scree.slopeMax = 46.0f;
    scree.slopeBlend = 6.0f;
    return s;
}

LandscapeHeightCacheParams MakeLandscapeHeightCacheParams(f32 originX, f32 originZ, f32 extentX,
                                                          f32 extentZ, f32 heightScale) {
    LandscapeHeightCacheParams p;
    p.originX = originX;
    p.originZ = originZ;
    p.sizeX = std::max(extentX, 1.0e-4f);
    p.sizeZ = std::max(extentZ, 1.0e-4f);
    // R16 samples as raw/65535; TerrainData decodes ((raw-32768)/32768)*heightScale.
    p.heightBase = -heightScale;
    p.heightRange = heightScale * (65535.0f / 32768.0f);
    return p;
}

void WrapMaterialWithAssetBlend(GraphMaterial& m, const AssetBlendSettings& s,
                                const LandscapeHeightCacheParams& c, const std::string& cachePath,
                                const LandscapeMaterialSpec* terrain) {
    Graph& g = m.graph;
    const NodeId output = g.OutputNode();

    // The colour the base blends toward: the landscape's *evaluated* surface
    // (dirt/cliff/snow by the terrain's own height + slope + curvature, from the
    // height cache) when a spec is given, else the flat Terrain Color.
    auto terrainColorNode = [&]() -> NodeId {
        bool anyTex = false;
        if (terrain)
            for (const auto& L : terrain->layers) anyTex = anyTex || (L.enabled && !L.baseColorTexture.empty());
        if (!terrain || !anyTex) {
            const NodeId t = g.AddNode("Constant3Vector", {-420.0f, 560.0f});
            Set(g, t, "value",
                PropertyValue(Math::Vec4{s.terrainColor.x, s.terrainColor.y, s.terrainColor.z, 1.0f}));
            return t;
        }
        // Terrain height + normal at this world XZ, from the height cache.
        auto setCache = [&](NodeId n) {
            Set(g, n, "texture", PropertyValue(cachePath));
            Set(g, n, "originX", PropertyValue(static_cast<f64>(c.originX)));
            Set(g, n, "originZ", PropertyValue(static_cast<f64>(c.originZ)));
            Set(g, n, "sizeX", PropertyValue(static_cast<f64>(c.sizeX)));
            Set(g, n, "sizeZ", PropertyValue(static_cast<f64>(c.sizeZ)));
            Set(g, n, "heightRange", PropertyValue(static_cast<f64>(c.heightRange)));
        };
        const NodeId hs = g.AddNode("LandscapeHeightSample", {-900.0f, 700.0f});
        setCache(hs);
        Set(g, hs, "heightBase", PropertyValue(static_cast<f64>(c.heightBase)));
        const NodeId tn = g.AddNode("LandscapeTerrainNormal", {-900.0f, 760.0f});
        setCache(tn);
        Set(g, tn, "cell", PropertyValue(static_cast<f64>(2.0)));
        // Auto layer weights from the spec's rules, driven by the terrain values.
        const NodeId weights = g.AddNode("LandscapeAutoLayerWeights", {-640.0f, 760.0f});
        g.Connect({hs, 0}, {weights, 0}, nullptr);  // Height
        g.Connect({tn, 0}, {weights, 1}, nullptr);  // Normal
        for (int l = 1; l <= 3; ++l) {
            const LandscapeMaterialLayer& L = terrain->layers[static_cast<usize>(l)];
            const std::string p = "l" + std::to_string(l);
            const bool on = L.enabled;
            Set(g, weights, p + "HeightEnabled", PropertyValue(on && L.heightRule));
            Set(g, weights, p + "HeightMin", PropertyValue(static_cast<f64>(L.heightMin)));
            Set(g, weights, p + "HeightMax", PropertyValue(static_cast<f64>(L.heightMax)));
            Set(g, weights, p + "HeightBlend", PropertyValue(static_cast<f64>(L.heightBlend)));
            Set(g, weights, p + "SlopeEnabled", PropertyValue(on && L.slopeRule));
            Set(g, weights, p + "SlopeMin", PropertyValue(static_cast<f64>(L.slopeMin)));
            Set(g, weights, p + "SlopeMax", PropertyValue(static_cast<f64>(L.slopeMax)));
            Set(g, weights, p + "SlopeBlend", PropertyValue(static_cast<f64>(L.slopeBlend)));
            Set(g, weights, p + "CurvEnabled", PropertyValue(on && L.curvatureRule));
            Set(g, weights, p + "CurvMin", PropertyValue(static_cast<f64>(L.curvatureMin)));
            Set(g, weights, p + "CurvMax", PropertyValue(static_cast<f64>(L.curvatureMax)));
            Set(g, weights, p + "CurvBlend", PropertyValue(static_cast<f64>(L.curvatureBlend)));
        }
        // Per-layer colour (triplanar texture x tint) -> layer blend.
        const NodeId lblend = g.AddNode("LandscapeLayerBlend", {-200.0f, 700.0f});
        f32 ty = 540.0f;
        for (u32 i = 0; i < 4; ++i) {
            const LandscapeMaterialLayer& L = terrain->layers[i];
            if (!L.enabled) continue;
            const NodeId tint = g.AddNode("VectorParameter", {-640.0f, ty});
            Set(g, tint, "name", PropertyValue("Terrain " + L.name + " Tint"));
            Set(g, tint, "default", PropertyValue(Math::Vec4{L.tint.x, L.tint.y, L.tint.z, 1.0f}));
            NodeId col = tint;
            if (!L.baseColorTexture.empty()) {
                const NodeId tex = g.AddNode("LandscapeTriplanarSample", {-520.0f, ty});
                Set(g, tex, "texture", PropertyValue(L.baseColorTexture));
                Set(g, tex, "projection", PropertyValue(static_cast<i64>(0)));
                Set(g, tex, "mappingScale", PropertyValue(static_cast<f64>(terrain->mappingScale)));
                Set(g, tex, "sharpness", PropertyValue(static_cast<f64>(4.0)));
                Set(g, tex, "macroScale", PropertyValue(static_cast<f64>(1.0)));
                Set(g, tex, "fadeDistance", PropertyValue(static_cast<f64>(1500.0)));
                Set(g, tex, "sampler", PropertyValue(static_cast<i64>(0)));
                col = g.AddNode("Multiply", {-360.0f, ty});
                g.Connect({tex, 0}, {col, 0}, nullptr);
                g.Connect({tint, 0}, {col, 1}, nullptr);
            }
            g.Connect({col, 0}, {lblend, i}, nullptr);
            ty += 60.0f;
        }
        g.Connect({weights, 0}, {lblend, 4}, nullptr);  // Weights pin
        return lblend;
    };

    // Height-cache sample -> contact mask, shared by the wrapped channels.
    const NodeId hs = g.AddNode("LandscapeHeightSample", {-640.0f, 420.0f});
    Set(g, hs, "texture", PropertyValue(cachePath));
    Set(g, hs, "originX", PropertyValue(static_cast<f64>(c.originX)));
    Set(g, hs, "originZ", PropertyValue(static_cast<f64>(c.originZ)));
    Set(g, hs, "sizeX", PropertyValue(static_cast<f64>(c.sizeX)));
    Set(g, hs, "sizeZ", PropertyValue(static_cast<f64>(c.sizeZ)));
    Set(g, hs, "heightBase", PropertyValue(static_cast<f64>(c.heightBase)));
    Set(g, hs, "heightRange", PropertyValue(static_cast<f64>(c.heightRange)));

    const NodeId cm = g.AddNode("LandscapeContactMask", {-420.0f, 420.0f});
    Set(g, cm, "distance", PropertyValue(static_cast<f64>(s.distance)));
    Set(g, cm, "falloff", PropertyValue(static_cast<f64>(s.falloff)));
    Set(g, cm, "strength", PropertyValue(static_cast<f64>(s.strength)));
    g.Connect({hs, 0}, {cm, 0}, nullptr);  // Height -> TerrainHeight
    g.Connect({hs, 1}, {cm, 1}, nullptr);  // Validity

    // Blend a channel's existing output toward the landscape by the mask. Only
    // channels with a real source are wrapped (so defaults are left untouched).
    if (s.baseColor) {
        const u32 pin = OutputPin("BaseColor");
        if (const auto src = g.Source({output, pin})) {
            const NodeId terrainN = terrainColorNode();
            const NodeId blend = g.AddNode("LandscapeAssetBlend", {-200.0f, 470.0f});
            g.Connect({src->node, src->pin}, {blend, 0}, nullptr);  // Asset
            g.Connect({terrainN, 0}, {blend, 1}, nullptr);          // Terrain
            g.Connect({cm, 0}, {blend, 2}, nullptr);                // Mask
            g.Connect({blend, 0}, {output, pin}, nullptr);          // replaces the output's source
        }
    }
    if (s.roughness) {
        const u32 pin = OutputPin("Roughness");
        if (const auto src = g.Source({output, pin})) {
            const NodeId roughTerrain = g.AddNode("Constant", {-420.0f, 680.0f});
            Set(g, roughTerrain, "value", PropertyValue(static_cast<f64>(0.92)));  // ground is rough
            const NodeId blend = g.AddNode("Lerp", {-200.0f, 650.0f});
            g.Connect({src->node, src->pin}, {blend, 0}, nullptr);  // A = asset roughness
            g.Connect({roughTerrain, 0}, {blend, 1}, nullptr);      // B = terrain roughness
            g.Connect({cm, 0}, {blend, 2}, nullptr);                // Alpha = mask
            g.Connect({blend, 0}, {output, pin}, nullptr);
        }
    }
}

GraphMaterial BuildLandscapeMaterial(const LandscapeMaterialSpec& spec) {
    GraphMaterial m;
    m.name = spec.name;
    Graph& g = m.graph;
    const NodeId output = g.OutputNode();
    if (MaterialGraph::Node* out = g.Find(output)) out->position = {620.0f, 0.0f};

    // Planar UVs feed the plain per-layer texture samples; the triplanar /
    // distance-tiling sampler reads the world position directly, so the coords
    // node is created only once a layer actually needs it.
    NodeId coords = 0;
    auto ensureCoords = [&]() -> NodeId {
        if (coords == 0) {
            coords = g.AddNode("LandscapeLayerCoords", {-900.0f, -60.0f});
            Set(g, coords, "mappingScale", PropertyValue(static_cast<f64>(spec.mappingScale)));
        }
        return coords;
    };

    // Emits a texture sample node for a layer's Base Color or Normal. Triplanar
    // and distance tiling are resolved per layer (each independent); a layer with
    // neither uses a plain planar TextureSampleParameter2D off the coords node.
    auto sampleTexture = [&](const LandscapeMaterialLayer& layer, const std::string& texture,
                             const std::string& label, const std::string& group, i64 sampler,
                             f32 py) -> NodeId {
        const bool tri = ResolveLayerFeature(layer.triplanar, spec.triplanar);
        const bool dist = ResolveLayerFeature(layer.distanceTiling, spec.distanceTiling);
        const char* nodeType = (tri || dist) ? "LandscapeTriplanarSample" : "TextureSampleParameter2D";
        const NodeId node = g.AddNode(nodeType, {-600.0f, py});
        Set(g, node, "name", PropertyValue(label));
        Set(g, node, "group", PropertyValue(group));
        Set(g, node, "texture", PropertyValue(texture));
        Set(g, node, "sampler", PropertyValue(sampler));
        if (tri || dist) {
            const f32 sharp = ResolveLayerValue(layer.triplanarSharpness, spec.triplanarSharpness);
            const f32 scale = ResolveLayerValue(layer.distanceTilingScale, spec.distanceTilingScale);
            const f32 fade = ResolveLayerValue(layer.distanceTilingFade, spec.distanceTilingFade);
            Set(g, node, "projection", PropertyValue(static_cast<i64>(tri ? 0 : 1)));
            Set(g, node, "mappingScale", PropertyValue(static_cast<f64>(spec.mappingScale)));
            Set(g, node, "sharpness", PropertyValue(static_cast<f64>(sharp)));
            Set(g, node, "macroScale", PropertyValue(static_cast<f64>(dist ? std::max(scale, 1.0f) : 1.0f)));
            Set(g, node, "fadeDistance", PropertyValue(static_cast<f64>(fade)));
        } else {
            g.Connect({ensureCoords(), 0}, {node, 0}, nullptr);
        }
        return node;
    };

    const NodeId weights = g.AddNode("LandscapeAutoLayerWeights", {-300.0f, 520.0f});
    for (int l = 1; l <= 3; ++l) {
        const LandscapeMaterialLayer& layer = spec.layers[static_cast<usize>(l)];
        const std::string p = "l" + std::to_string(l);
        const bool on = layer.enabled;
        Set(g, weights, p + "HeightEnabled", PropertyValue(on && layer.heightRule));
        Set(g, weights, p + "HeightMin", PropertyValue(static_cast<f64>(layer.heightMin)));
        Set(g, weights, p + "HeightMax", PropertyValue(static_cast<f64>(layer.heightMax)));
        Set(g, weights, p + "HeightBlend", PropertyValue(static_cast<f64>(layer.heightBlend)));
        Set(g, weights, p + "SlopeEnabled", PropertyValue(on && layer.slopeRule));
        Set(g, weights, p + "SlopeMin", PropertyValue(static_cast<f64>(layer.slopeMin)));
        Set(g, weights, p + "SlopeMax", PropertyValue(static_cast<f64>(layer.slopeMax)));
        Set(g, weights, p + "SlopeBlend", PropertyValue(static_cast<f64>(layer.slopeBlend)));
        Set(g, weights, p + "CurvEnabled", PropertyValue(on && layer.curvatureRule));
        Set(g, weights, p + "CurvMin", PropertyValue(static_cast<f64>(layer.curvatureMin)));
        Set(g, weights, p + "CurvMax", PropertyValue(static_cast<f64>(layer.curvatureMax)));
        Set(g, weights, p + "CurvBlend", PropertyValue(static_cast<f64>(layer.curvatureBlend)));
    }

    // Height-based blending sharpens the weights by each layer's height before
    // they drive the attribute blends, so Base Color, Normal and Roughness all
    // follow the same interlocking boundary.
    NodeId heightBlend = 0;
    if (spec.heightBlend) {
        heightBlend = g.AddNode("LandscapeHeightBlend", {40.0f, 520.0f});
        Set(g, heightBlend, "width", PropertyValue(static_cast<f64>(spec.heightBlendContrast)));
        g.Connect({weights, 0}, {heightBlend, 0}, nullptr);
    }

    // Biome mask: a large-scale world-space selector in [0,1]; each layer's tint
    // (and, when set, base colour) cross-fades to its Biome B look across it.
    NodeId biomeMask = 0;
    if (spec.biomes) {
        biomeMask = g.AddNode("LandscapeBiomeMask", {-900.0f, 300.0f});
        Set(g, biomeMask, "scale", PropertyValue(static_cast<f64>(spec.biomeScale)));
        Set(g, biomeMask, "contrast", PropertyValue(static_cast<f64>(spec.biomeContrast)));
    }

    const NodeId colorBlend = g.AddNode("LandscapeLayerBlend", {300.0f, -200.0f});
    const NodeId roughBlend = g.AddNode("LandscapeLayerBlend", {300.0f, 340.0f});
    bool anyNormal = false;
    for (const LandscapeMaterialLayer& layer : spec.layers) {
        anyNormal = anyNormal || (layer.enabled && !layer.normalTexture.empty());
    }
    const NodeId normalBlend = anyNormal ? g.AddNode("LandscapeLayerBlend", {300.0f, 80.0f}) : 0;

    f32 y = -420.0f;
    for (u32 i = 0; i < 4; ++i) {
        const LandscapeMaterialLayer& layer = spec.layers[i];
        if (!layer.enabled) continue;

        // Base Color: Tint (a parameter, so instances recolour it) times the
        // layer's texture when it has one. With biomes on, the tint (and base
        // colour, when a Biome B texture is set) cross-fade to the B look by the
        // biome mask.
        const NodeId tint = g.AddNode("VectorParameter", {-300.0f, y});
        Set(g, tint, "name", PropertyValue(layer.name + " Tint"));
        Set(g, tint, "group", PropertyValue(layer.name));
        Set(g, tint, "default", PropertyValue(Math::Vec4{layer.tint.x, layer.tint.y, layer.tint.z, 1.0f}));
        NodeId tintNode = tint;
        if (biomeMask != 0) {
            const NodeId tintB = g.AddNode("VectorParameter", {-300.0f, y + 40.0f});
            Set(g, tintB, "name", PropertyValue(layer.name + " Tint B"));
            Set(g, tintB, "group", PropertyValue(layer.name));
            Set(g, tintB, "default",
                PropertyValue(Math::Vec4{layer.biomeTintB.x, layer.biomeTintB.y, layer.biomeTintB.z, 1.0f}));
            tintNode = g.AddNode("Lerp", {-180.0f, y});
            g.Connect({tint, kPinRGB}, {tintNode, 0}, nullptr);
            g.Connect({tintB, kPinRGB}, {tintNode, 1}, nullptr);
            g.Connect({biomeMask, 0}, {tintNode, 2}, nullptr);
        }

        NodeId color = tintNode;
        NodeId baseTex = 0;
        if (!layer.baseColorTexture.empty()) {
            baseTex = sampleTexture(layer, layer.baseColorTexture, layer.name + " Base Color", layer.name,
                                    kSamplerColor, y);
            NodeId texNode = baseTex;
            if (biomeMask != 0 && !layer.biomeBaseColorB.empty()) {
                const NodeId texB = sampleTexture(layer, layer.biomeBaseColorB, layer.name + " Base Color B",
                                                  layer.name, kSamplerColor, y - 110.0f);
                texNode = g.AddNode("Lerp", {-180.0f, y - 40.0f});
                g.Connect({baseTex, kPinRGB}, {texNode, 0}, nullptr);
                g.Connect({texB, kPinRGB}, {texNode, 1}, nullptr);
                g.Connect({biomeMask, 0}, {texNode, 2}, nullptr);
            }
            color = g.AddNode("Multiply", {-80.0f, y});
            g.Connect({texNode, kPinRGB}, {color, 0}, nullptr);
            g.Connect({tintNode, kPinRGB}, {color, 1}, nullptr);
        }
        g.Connect({color, kPinRGB}, {colorBlend, i}, nullptr);

        // Height source for this layer: its height map when set, otherwise the
        // base colour sample (luminance). A tint-only layer feeds nothing (0).
        if (heightBlend != 0) {
            NodeId hsrc = baseTex;
            if (!layer.heightTexture.empty())
                hsrc = sampleTexture(layer, layer.heightTexture, layer.name + " Height", layer.name,
                                     kSamplerHeight, y + 220.0f);
            if (hsrc != 0) g.Connect({hsrc, kPinRGB}, {heightBlend, 1 + i}, nullptr);
        }

        if (normalBlend != 0) {
            NodeId normal;
            if (!layer.normalTexture.empty()) {
                normal = sampleTexture(layer, layer.normalTexture, layer.name + " Normal", layer.name,
                                       kSamplerNormal, y + 110.0f);
            } else {
                normal = g.AddNode("Constant3Vector", {-300.0f, y + 110.0f});
                Set(g, normal, "value", PropertyValue(Math::Vec4{0.0f, 0.0f, 1.0f, 0.0f}));
            }
            g.Connect({normal, kPinRGB}, {normalBlend, i}, nullptr);
        }

        const NodeId rough = g.AddNode("ScalarParameter", {-80.0f, y + 150.0f});
        Set(g, rough, "name", PropertyValue(layer.name + " Roughness"));
        Set(g, rough, "group", PropertyValue(layer.name));
        Set(g, rough, "default", PropertyValue(static_cast<f64>(layer.roughness)));
        Set(g, rough, "sliderMax", PropertyValue(1.0));
        g.Connect({rough, 0}, {roughBlend, i}, nullptr);
        y += 260.0f;
    }

    // All attribute blends share the (optionally height-adjusted) weights.
    const NodeId weightsOut = heightBlend != 0 ? heightBlend : weights;
    g.Connect({weightsOut, 0}, {colorBlend, kBlendWeightsPin}, nullptr);
    g.Connect({weightsOut, 0}, {roughBlend, kBlendWeightsPin}, nullptr);
    g.Connect({colorBlend, 0}, {output, OutputPin("BaseColor")}, nullptr);
    g.Connect({roughBlend, 0}, {output, OutputPin("Roughness")}, nullptr);
    if (normalBlend != 0) {
        g.Connect({weightsOut, 0}, {normalBlend, kBlendWeightsPin}, nullptr);
        g.Connect({normalBlend, 0}, {output, OutputPin("Normal")}, nullptr);
    }
    return m;
}

std::optional<LandscapeMaterialSpec> ReadLandscapeMaterialSpec(const GraphMaterial& material) {
    const Graph& g = material.graph;
    auto prop = [](const MaterialGraph::Node* n, const std::string& key) -> const PropertyValue* {
        if (!n) return nullptr;
        auto it = n->properties.find(key);
        return it == n->properties.end() ? nullptr : &it->second;
    };
    auto num = [&](const MaterialGraph::Node* n, const std::string& key, f32 fallback) {
        const PropertyValue* v = prop(n, key);
        return v ? static_cast<f32>(v->AsFloat()) : fallback;
    };
    auto flag = [&](const MaterialGraph::Node* n, const std::string& key) {
        const PropertyValue* v = prop(n, key);
        return v && v->AsBool();
    };
    auto str = [&](const MaterialGraph::Node* n, const std::string& key) {
        const PropertyValue* v = prop(n, key);
        return v ? v->AsString() : std::string{};
    };
    auto source = [&](NodeId node, u32 pin) -> const MaterialGraph::Node* {
        const auto s = g.Source({node, pin});
        return s ? g.Find(s->node) : nullptr;
    };

    // The layer blends feeding the output; Base Color identifies a landscape
    // material built by BuildLandscapeMaterial.
    const MaterialGraph::Node* colorBlend = source(g.OutputNode(), OutputPin("BaseColor"));
    if (!colorBlend || colorBlend->type != "LandscapeLayerBlend") return std::nullopt;
    // The blend's weights come either straight from the auto-weights node or
    // through a Landscape Height Blend (height-based blending) in between.
    const MaterialGraph::Node* weights = source(colorBlend->id, kBlendWeightsPin);
    const MaterialGraph::Node* heightBlend = nullptr;
    if (weights && weights->type == "LandscapeHeightBlend") {
        heightBlend = weights;
        weights = source(heightBlend->id, 0);  // its Weights input is the auto-weights
    }
    if (!weights || weights->type != "LandscapeAutoLayerWeights") return std::nullopt;
    const MaterialGraph::Node* roughBlend = source(g.OutputNode(), OutputPin("Roughness"));
    if (roughBlend && roughBlend->type != "LandscapeLayerBlend") roughBlend = nullptr;
    const MaterialGraph::Node* normalBlend = source(g.OutputNode(), OutputPin("Normal"));
    if (normalBlend && normalBlend->type != "LandscapeLayerBlend") normalBlend = nullptr;

    LandscapeMaterialSpec spec;
    spec.name = material.name.empty() ? spec.name : material.name;
    if (heightBlend) {
        spec.heightBlend = true;
        spec.heightBlendContrast = num(heightBlend, "width", spec.heightBlendContrast);
    }
    // Material-level numeric defaults, gathered from whichever sampler carries
    // them (the per-layer feature flags are resolved from each layer's node
    // below). Triplanar / distance tiling are per layer now, so the material
    // checkbox reflects whether every textured layer uses the feature.
    for (const MaterialGraph::Node& n : g.Nodes()) {
        if (n.type == "LandscapeBiomeMask") {
            spec.biomes = true;
            spec.biomeScale = num(&n, "scale", spec.biomeScale);
            spec.biomeContrast = num(&n, "contrast", spec.biomeContrast);
        }
        if (n.type == "LandscapeLayerCoords") spec.mappingScale = num(&n, "mappingScale", spec.mappingScale);
        if (n.type == "LandscapeTriplanarSample") {
            spec.mappingScale = num(&n, "mappingScale", spec.mappingScale);
            spec.triplanarSharpness = num(&n, "sharpness", spec.triplanarSharpness);
            const f32 macro = num(&n, "macroScale", 1.0f);
            if (macro > 1.0001f) {
                spec.distanceTilingScale = macro;
                spec.distanceTilingFade = num(&n, "fadeDistance", spec.distanceTilingFade);
            }
        }
    }
    // Resolves a layer's triplanar / distance-tiling overrides from one of its
    // sample nodes (base colour or normal). A plain TextureSampleParameter2D
    // means neither feature; a tint/flat-only layer keeps Inherit.
    auto readFeatures = [&](const MaterialGraph::Node* tex, LandscapeMaterialLayer& layer) {
        if (!tex) return;
        if (tex->type == "TextureSampleParameter2D") {
            layer.triplanar = LayerFeature::Off;
            layer.distanceTiling = LayerFeature::Off;
        } else if (tex->type == "LandscapeTriplanarSample") {
            const bool planar = static_cast<int>(num(tex, "projection", 0.0f)) == 1;
            const bool dist = num(tex, "macroScale", 1.0f) > 1.0001f;
            layer.triplanar = planar ? LayerFeature::Off : LayerFeature::On;
            layer.distanceTiling = dist ? LayerFeature::On : LayerFeature::Off;
            // Pin a per-layer numeric only when it differs from the material
            // default; otherwise leave it inheriting so the master knob tracks it.
            if (!planar) {
                const f32 sh = num(tex, "sharpness", spec.triplanarSharpness);
                if (std::fabs(sh - spec.triplanarSharpness) > 1e-3f) layer.triplanarSharpness = sh;
            }
            if (dist) {
                const f32 mc = num(tex, "macroScale", spec.distanceTilingScale);
                if (std::fabs(mc - spec.distanceTilingScale) > 1e-3f) layer.distanceTilingScale = mc;
                const f32 fd = num(tex, "fadeDistance", spec.distanceTilingFade);
                if (std::fabs(fd - spec.distanceTilingFade) > 0.5f) layer.distanceTilingFade = fd;
            }
        }
    };
    auto stripSuffix = [](std::string name, std::string_view suffix) {
        if (name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
            name.resize(name.size() - suffix.size());
        return name;
    };
    // Biome masking inserts a Lerp(A, B, mask) in front of the tint and (when a
    // Biome B texture is set) the base-colour sample; resolve the A / B sides.
    auto lerpA = [&](const MaterialGraph::Node* n) -> const MaterialGraph::Node* {
        return (n && n->type == "Lerp") ? source(n->id, 0) : n;
    };
    auto lerpB = [&](const MaterialGraph::Node* n) -> const MaterialGraph::Node* {
        return (n && n->type == "Lerp") ? source(n->id, 1) : nullptr;
    };
    auto isSample = [](const MaterialGraph::Node* n) {
        return n && (n->type == "TextureSampleParameter2D" || n->type == "LandscapeTriplanarSample");
    };
    for (u32 i = 0; i < 4; ++i) {
        LandscapeMaterialLayer& layer = spec.layers[i];
        const MaterialGraph::Node* color = source(colorBlend->id, i);
        if (!color) {
            layer.enabled = false;
            layer.name = "Layer " + std::to_string(i);
            continue;
        }
        layer.enabled = true;
        const MaterialGraph::Node* tintNode = color;  // tint, or Multiply's tint pin
        if (color->type == "Multiply") {
            const MaterialGraph::Node* texNode = source(color->id, 0);
            tintNode = source(color->id, 1);
            const MaterialGraph::Node* texA = lerpA(texNode);
            const MaterialGraph::Node* texB = lerpB(texNode);
            if (isSample(texA)) layer.baseColorTexture = str(texA, "texture");
            if (isSample(texB)) layer.biomeBaseColorB = str(texB, "texture");
            readFeatures(texA, layer);
        }
        const MaterialGraph::Node* tintA = lerpA(tintNode);
        const MaterialGraph::Node* tintB = lerpB(tintNode);
        if (tintA && tintA->type == "VectorParameter") {
            layer.name = stripSuffix(str(tintA, "name"), " Tint");
            const Math::Vec4 c = prop(tintA, "default") ? prop(tintA, "default")->AsVec4() : Math::Vec4{1, 1, 1, 1};
            layer.tint = {c.x, c.y, c.z};
        }
        if (tintB && tintB->type == "VectorParameter") {
            const Math::Vec4 c = prop(tintB, "default") ? prop(tintB, "default")->AsVec4() : Math::Vec4{1, 1, 1, 1};
            layer.biomeTintB = {c.x, c.y, c.z};
        }
        if (normalBlend) {
            const MaterialGraph::Node* normal = source(normalBlend->id, i);
            if (normal && (normal->type == "TextureSampleParameter2D" || normal->type == "LandscapeTriplanarSample"))
                layer.normalTexture = str(normal, "texture");
            readFeatures(normal, layer);
        }
        if (roughBlend) {
            const MaterialGraph::Node* rough = source(roughBlend->id, i);
            if (rough) layer.roughness = num(rough, "default", layer.roughness);
        }
        // Height-based blending: a dedicated height sample (not the base colour
        // sample reused for luminance) means this layer has its own height map.
        if (heightBlend) {
            const MaterialGraph::Node* hs = source(heightBlend->id, 1 + i);
            if (hs && (hs->type == "TextureSampleParameter2D" || hs->type == "LandscapeTriplanarSample")) {
                const std::string htex = str(hs, "texture");
                if (!htex.empty() && htex != layer.baseColorTexture) layer.heightTexture = htex;
            }
        }
        if (i >= 1) {
            const std::string p = "l" + std::to_string(i);
            layer.heightRule = flag(weights, p + "HeightEnabled");
            layer.heightMin = num(weights, p + "HeightMin", layer.heightMin);
            layer.heightMax = num(weights, p + "HeightMax", layer.heightMax);
            layer.heightBlend = num(weights, p + "HeightBlend", layer.heightBlend);
            layer.slopeRule = flag(weights, p + "SlopeEnabled");
            layer.slopeMin = num(weights, p + "SlopeMin", layer.slopeMin);
            layer.slopeMax = num(weights, p + "SlopeMax", layer.slopeMax);
            layer.slopeBlend = num(weights, p + "SlopeBlend", layer.slopeBlend);
            layer.curvatureRule = flag(weights, p + "CurvEnabled");
            layer.curvatureMin = num(weights, p + "CurvMin", layer.curvatureMin);
            layer.curvatureMax = num(weights, p + "CurvMax", layer.curvatureMax);
            layer.curvatureBlend = num(weights, p + "CurvBlend", layer.curvatureBlend);
        }
    }
    // The material-level checkboxes mirror the layers: "on" only when every
    // textured layer uses the feature (the uniform case); they also seed new
    // layers. Mixed layers leave the master off but keep their own overrides.
    int textured = 0, tri = 0, dist = 0;
    for (const LandscapeMaterialLayer& layer : spec.layers) {
        if (!layer.enabled || (layer.baseColorTexture.empty() && layer.normalTexture.empty())) continue;
        ++textured;
        if (ResolveLayerFeature(layer.triplanar, false)) ++tri;
        if (ResolveLayerFeature(layer.distanceTiling, false)) ++dist;
    }
    spec.triplanar = textured > 0 && tri == textured;
    spec.distanceTiling = textured > 0 && dist == textured;
    return spec;
}

}  // namespace Luma::Material
