// Landscape expressions -> GLSL (helpers in material_functions.glsl).

#include <algorithm>
#include <array>

#include "Common.h"

namespace Luma::MaterialCompiler::Detail {
namespace {

using MaterialGraph::ExpressionDesc;
using MaterialGraph::Node;
using MaterialGraph::ValueType;

std::string Lit(f32 x, f32 y, f32 z, f32 w) { return GlslLiteral({x, y, z, w}, ValueType::Float4); }
std::string Lit2(f32 x, f32 y) { return GlslLiteral({x, y, 0, 0}, ValueType::Float2); }
std::string Lit1(f32 x) { return GlslLiteral({x, 0, 0, 0}, ValueType::Float1); }

i32 LandscapeLayerCoords(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    const f32 scale = std::max(static_cast<f32>(PropF(d, n, "mappingScale")), 0.0001f);
    return t.Emit("LumaLandscapeCoords(P.worldPos.xz, " + Lit1(scale) + ", " +
                      Lit1(static_cast<f32>(PropF(d, n, "mappingRotation"))) + ", " +
                      Lit2(static_cast<f32>(PropF(d, n, "mappingPanU")),
                           static_cast<f32>(PropF(d, n, "mappingPanV"))) +
                      ")",
                  ValueType::Float2, Frequency::Varying);
}

// Rules of layer `l` as (min, max, blend, enabled) for height, slope and
// curvature.
std::array<std::string, 3> Rules(const ExpressionDesc& d, const Node& n, int l) {
    const std::string p = "l" + std::to_string(l);
    auto f = [&](const char* k) { return static_cast<f32>(PropF(d, n, p + k)); };
    const std::string h = Lit(f("HeightMin"), f("HeightMax"), std::max(f("HeightBlend"), 0.0f),
                              PropB(d, n, p + "HeightEnabled") ? 1.0f : 0.0f);
    const std::string s = Lit(f("SlopeMin"), f("SlopeMax"), std::max(f("SlopeBlend"), 0.0f),
                              PropB(d, n, p + "SlopeEnabled") ? 1.0f : 0.0f);
    const std::string c = Lit(f("CurvMin"), f("CurvMax"), std::max(f("CurvBlend"), 0.0f),
                              PropB(d, n, p + "CurvEnabled") ? 1.0f : 0.0f);
    return {h, s, c};
}

i32 LandscapeAutoLayerWeights(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    i32 height = t.Cast(InOr(t, n, 0, t.Reference("P.worldPos.y", ValueType::Float1, Frequency::Varying)),
                        ValueType::Float1, n.id);
    const i32 normal = t.Cast(InOr(t, n, 1, t.Reference("P.worldNormal", ValueType::Float3, Frequency::Varying)),
                              ValueType::Float3, n.id);
    if (height < 0 || normal < 0) return -1;
    if (Linked(t, n, 2)) {
        const i32 offset = t.Cast(In(t, n, 2), ValueType::Float1, n.id);
        if (offset < 0) return -1;
        height = t.Binary("+", height, offset, n.id);
        if (height < 0) return -1;
    }
    std::string args = t.ChunkAt(height).code + ", " + t.ChunkAt(normal).code;
    for (int l = 1; l <= 3; ++l) {
        const auto rules = Rules(d, n, l);
        args += ", " + rules[0] + ", " + rules[1] + ", " + rules[2];
    }
    return t.Emit("LumaLandscapeAutoWeights(" + args + ")", ValueType::Float4, Frequency::Varying);
}

i32 LandscapeHeightSample(Translator& t, const Node& n, const ExpressionDesc& d, u32 outputPin) {
    // Build (height, validity) once; Height is output 0, Validity output 1.
    const i32 hv = t.Memo(n.id, "hv", [&]() -> i32 {
        ParameterInfo p = ParamFromProperties(d, n, ParameterInfo::Kind::Texture);
        TextureSlot slot = SlotFromProperties(d, n);
        p.defaultTexture = slot.defaultTexture;
        const i32 tex = t.Texture(std::move(slot), &p);
        if (tex < 0) return -1;
        const f32 ox = static_cast<f32>(PropF(d, n, "originX"));
        const f32 oz = static_cast<f32>(PropF(d, n, "originZ"));
        const f32 invX = 1.0f / std::max(static_cast<f32>(PropF(d, n, "sizeX")), 1.0e-4f);
        const f32 invZ = 1.0f / std::max(static_cast<f32>(PropF(d, n, "sizeZ")), 1.0e-4f);
        const f32 base = static_cast<f32>(PropF(d, n, "heightBase"));
        const f32 range = static_cast<f32>(PropF(d, n, "heightRange"));
        return t.Emit("LumaLandscapeHeightSample(" + t.ChunkAt(tex).code + ", P.worldPos.xz, " +
                          Lit2(ox, oz) + ", " + Lit2(invX, invZ) + ", " + Lit1(base) + ", " + Lit1(range) +
                          ")",
                      ValueType::Float2, Frequency::Varying);
    });
    if (hv < 0) return -1;
    return Swizzle(t, hv, std::string(1, outputPin == 1 ? 'y' : 'x'));
}

i32 LandscapeTerrainNormal(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    const i32 tex = t.Memo(n.id, "texture", [&]() -> i32 {
        ParameterInfo p = ParamFromProperties(d, n, ParameterInfo::Kind::Texture);
        TextureSlot slot = SlotFromProperties(d, n);
        p.defaultTexture = slot.defaultTexture;
        return t.Texture(std::move(slot), &p);
    });
    if (tex < 0) return -1;
    const f32 ox = static_cast<f32>(PropF(d, n, "originX"));
    const f32 oz = static_cast<f32>(PropF(d, n, "originZ"));
    const f32 invX = 1.0f / std::max(static_cast<f32>(PropF(d, n, "sizeX")), 1.0e-4f);
    const f32 invZ = 1.0f / std::max(static_cast<f32>(PropF(d, n, "sizeZ")), 1.0e-4f);
    const f32 range = static_cast<f32>(PropF(d, n, "heightRange"));
    const f32 cell = std::max(static_cast<f32>(PropF(d, n, "cell")), 1.0e-3f);
    return t.Emit("LumaLandscapeTerrainNormal(" + t.ChunkAt(tex).code + ", P.worldPos.xz, " +
                      Lit2(ox, oz) + ", " + Lit2(invX, invZ) + ", " + Lit1(range) + ", " + Lit1(cell) + ")",
                  ValueType::Float3, Frequency::Varying);
}

i32 LandscapeContactMask(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    const i32 height = t.Cast(In(t, n, 0), ValueType::Float1, n.id);
    if (height < 0) return -1;
    std::string validity = "1.0";
    if (Linked(t, n, 1)) {
        const i32 v = t.Cast(In(t, n, 1), ValueType::Float1, n.id);
        if (v < 0) return -1;
        validity = t.ChunkAt(v).code;
    }
    const f32 dist = std::max(static_cast<f32>(PropF(d, n, "distance")), 1.0e-4f);
    const f32 falloff = std::max(static_cast<f32>(PropF(d, n, "falloff")), 1.0e-3f);
    const f32 strength = std::clamp(static_cast<f32>(PropF(d, n, "strength")), 0.0f, 1.0f);
    return t.Emit("LumaLandscapeContactMask(" + t.ChunkAt(height).code + ", " + validity + ", " +
                      Lit1(dist) + ", " + Lit1(falloff) + ", " + Lit1(strength) + ")",
                  ValueType::Float1, Frequency::Varying);
}

i32 LandscapeAssetBlend(Translator& t, const Node& n, const ExpressionDesc&, u32) {
    const i32 asset = t.Cast(In(t, n, 0), ValueType::Float3, n.id);
    const i32 terrain = t.Cast(In(t, n, 1), ValueType::Float3, n.id);
    const i32 mask = t.Cast(In(t, n, 2), ValueType::Float1, n.id);
    if (asset < 0 || terrain < 0 || mask < 0) return -1;
    return t.Emit("LumaLandscapeAssetBlend(" + t.ChunkAt(asset).code + ", " + t.ChunkAt(terrain).code +
                      ", " + t.ChunkAt(mask).code + ")",
                  ValueType::Float3, Frequency::Varying);
}

i32 LandscapeNormalBlend(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    const i32 asset = t.Cast(In(t, n, 0), ValueType::Float3, n.id);
    const i32 terrain = t.Cast(In(t, n, 1), ValueType::Float3, n.id);
    const i32 mask = t.Cast(In(t, n, 2), ValueType::Float1, n.id);
    if (asset < 0 || terrain < 0 || mask < 0) return -1;
    const f32 strength = std::clamp(static_cast<f32>(PropF(d, n, "strength")), 0.0f, 1.0f);
    return t.Emit("LumaLandscapeNormalBlend(" + t.ChunkAt(asset).code + ", " + t.ChunkAt(terrain).code +
                      ", " + t.ChunkAt(mask).code + ", " + Lit1(strength) + ")",
                  ValueType::Float3, Frequency::Varying);
}

i32 LandscapeBiomeMask(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    const f32 scale = std::max(static_cast<f32>(PropF(d, n, "scale")), 1.0e-3f);
    const f32 contrast = std::max(static_cast<f32>(PropF(d, n, "contrast")), 1.0e-3f);
    return t.Emit("LumaLandscapeBiomeMask(P.worldPos.xz, " + Lit1(scale) + ", " + Lit1(contrast) + ")",
                  ValueType::Float1, Frequency::Varying);
}

i32 LandscapeHeightBlend(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    const i32 weights = t.Cast(In(t, n, 0), ValueType::Float4, n.id);
    if (weights < 0) return -1;
    std::array<std::string, 4> h;
    for (u32 i = 0; i < 4; ++i) {
        if (Linked(t, n, 1 + i)) {
            const i32 c = t.Cast(In(t, n, 1 + i), ValueType::Float3, n.id);
            if (c < 0) return -1;
            h[i] = t.ChunkAt(c).code;
        } else {
            h[i] = GlslLiteral({0, 0, 0, 0}, ValueType::Float3);  // no height source: luminance 0
        }
    }
    const f32 width = std::max(static_cast<f32>(PropF(d, n, "width")), 0.001f);
    return t.Emit("LumaLandscapeHeightBlend(" + t.ChunkAt(weights).code + ", " + h[0] + ", " + h[1] +
                      ", " + h[2] + ", " + h[3] + ", " + Lit1(width) + ")",
                  ValueType::Float4, Frequency::Varying);
}

i32 LandscapeLayerBlend(Translator& t, const Node& n, const ExpressionDesc&, u32) {
    const i32 weights = t.Cast(In(t, n, 4), ValueType::Float4, n.id);
    if (weights < 0) return -1;
    std::array<i32, 4> layers{-1, -1, -1, -1};
    u32 width = 0;
    for (u32 i = 0; i < 4; ++i) {
        if (!Linked(t, n, i)) continue;
        layers[i] = In(t, n, i);
        if (layers[i] < 0) return -1;
        const u32 w = Width(t.ChunkAt(layers[i]).type);
        if (w == 0) {
            t.Error(n.id, static_cast<i32>(i), "Landscape Layer Blend layers must be float values");
            return -1;
        }
        width = std::max(width, w);
    }
    if (width == 0) {
        t.Error(n.id, -1, "Landscape Layer Blend has no layers connected");
        return -1;
    }
    const ValueType type = FloatType(width);
    const std::string w = t.ChunkAt(weights).code;
    static constexpr const char* kLane[4] = {"x", "y", "z", "w"};
    std::string sum, total;
    for (u32 i = 0; i < 4; ++i) {
        if (layers[i] < 0) continue;
        const i32 v = t.Cast(layers[i], type, n.id);
        if (v < 0) return -1;
        const std::string lane = "(" + w + ")." + kLane[i];
        sum += (sum.empty() ? "" : " + ") + std::string("(") + t.ChunkAt(v).code + ") * " + lane;
        total += (total.empty() ? "" : " + ") + lane;
    }
    // Renormalise over the connected layers (an unconnected layer's coverage
    // falls through to the others instead of turning black).
    return t.Emit("((" + sum + ") / max(" + total + ", 1e-4))", type, Frequency::Varying);
}

i32 LandscapeTriplanarSample(Translator& t, const Node& n, const ExpressionDesc& d, u32) {
    // Bind the texture once (a bindless slot), like TextureSampleParameter2D.
    const i32 texture = t.Memo(n.id, "texture", [&]() -> i32 {
        ParameterInfo p = ParamFromProperties(d, n, ParameterInfo::Kind::Texture);
        TextureSlot slot = SlotFromProperties(d, n);
        p.defaultTexture = slot.defaultTexture;
        return t.Texture(std::move(slot), &p);
    });
    if (texture < 0) return -1;
    const std::string slot = t.ChunkAt(texture).code;
    const f32 scale = std::max(static_cast<f32>(PropF(d, n, "mappingScale")), 1.0e-4f);
    const f32 sharp = std::max(static_cast<f32>(PropF(d, n, "sharpness")), 1.0f);
    const std::string invScale = Lit1(1.0f / scale);
    const auto type = static_cast<SamplerType>(PropI(d, n, "sampler"));
    const bool planar = PropI(d, n, "projection") == 1;
    // Distance macro tiling applies to colour only (macroScale <= 1 disables it).
    const f32 macro = std::max(static_cast<f32>(PropF(d, n, "macroScale")), 1.0f);
    const f32 fade = std::max(static_cast<f32>(PropF(d, n, "fadeDistance")), 1.0f);
    if (planar) {
        // Flat world X/Z projection; distance tiling without the triplanar blend.
        if (type == SamplerType::Normal)
            return t.Emit("LumaPlanarNormal(" + slot + ", P.worldPos, " + invScale + ")",
                          ValueType::Float3, Frequency::Varying);
        return t.Emit("LumaPlanar(" + slot + ", P.worldPos, " + invScale + ", " + Lit1(macro) + ", " +
                          Lit1(fade) + ")",
                      ValueType::Float3, Frequency::Varying);
    }
    const std::string base = slot + ", P.worldPos, P.worldNormal, " + invScale + ", " + Lit1(sharp);
    if (type == SamplerType::Normal)
        return t.Emit("LumaTriplanarNormal(" + base + ")", ValueType::Float3, Frequency::Varying);
    const std::string args = base + ", " + Lit1(macro) + ", " + Lit1(fade);
    return t.Emit("LumaTriplanar(" + args + ")", ValueType::Float3, Frequency::Varying);
}

}  // namespace

void RegisterLandscape(Table& table) {
    table["LandscapeLayerCoords"] = &LandscapeLayerCoords;
    table["LandscapeAutoLayerWeights"] = &LandscapeAutoLayerWeights;
    table["LandscapeLayerBlend"] = &LandscapeLayerBlend;
    table["LandscapeHeightBlend"] = &LandscapeHeightBlend;
    table["LandscapeBiomeMask"] = &LandscapeBiomeMask;
    table["LandscapeHeightSample"] = &LandscapeHeightSample;
    table["LandscapeTerrainNormal"] = &LandscapeTerrainNormal;
    table["LandscapeContactMask"] = &LandscapeContactMask;
    table["LandscapeAssetBlend"] = &LandscapeAssetBlend;
    table["LandscapeNormalBlend"] = &LandscapeNormalBlend;
    table["LandscapeTriplanarSample"] = &LandscapeTriplanarSample;
}

}  // namespace Luma::MaterialCompiler::Detail
