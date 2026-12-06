#include "Luma/Material/MaterialFromTextures.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <unordered_map>

#include "Luma/MaterialGraph/ExpressionRegistry.h"

namespace Luma::Material {
namespace {

using MaterialGraph::Graph;
using MaterialGraph::NodeId;
using MaterialGraph::PropertyValue;

// Texture Sample "sampler" enum indices, and the sample node's channel outputs.
constexpr i64 kSamplerColor = 0, kSamplerLinear = 1, kSamplerNormal = 2;
constexpr u32 kPinRGB = 0, kPinR = 1, kPinG = 2, kPinB = 3, kPinA = 4;

// Index of the Material Output input named `name` (BaseColor, Normal, ...).
u32 OutputPin(std::string_view name) {
    const auto* d = MaterialGraph::ExpressionRegistry::Get().Find(Graph::kOutputType);
    if (d) {
        for (u32 i = 0; i < d->inputs.size(); ++i)
            if (d->inputs[i].name == name) return i;
    }
    return 0;
}

u32 ScalarChannelPin(TextureChannel c) {
    switch (c) {
        case TextureChannel::G: return kPinG;
        case TextureChannel::B: return kPinB;
        case TextureChannel::A: return kPinA;
        case TextureChannel::R:
        case TextureChannel::RGB: break;
    }
    return kPinR;
}

// A material-output parameter that the clean graph wires a texture into.
struct OutputWire {
    MaterialParameter parameter;
    const char* pin;  // Material Output input name
    bool color;       // true: read RGB; false: read the input's scalar channel
};
constexpr OutputWire kWires[] = {
    {MaterialParameter::BaseColor, "BaseColor", true},
    {MaterialParameter::Metallic, "Metallic", false},
    {MaterialParameter::Specular, "Specular", false},
    {MaterialParameter::Roughness, "Roughness", false},
    {MaterialParameter::Normal, "Normal", true},
    {MaterialParameter::EmissiveColor, "EmissiveColor", true},
    {MaterialParameter::AmbientOcclusion, "AmbientOcclusion", false},
    {MaterialParameter::OpacityMask, "OpacityMask", false},
};

// Splits the asset name (last path component) into tokens, keeping case.
std::vector<std::string> Tokens(const std::string& virtualPath) {
    const std::string name = virtualPath.substr(virtualPath.find_last_of('/') + 1);
    std::vector<std::string> out;
    std::string cur;
    for (char c : name) {
        if (c == '_' || c == '-' || c == '.' || c == ' ') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool Is(const std::string& token, std::initializer_list<const char*> names) {
    const std::string t = Lower(token);
    for (const char* n : names) {
        if (t == n) return true;
    }
    return false;
}

enum class Role {
    None, BaseColor, Normal, Roughness, Metallic, AO, Packed, Emissive, Opacity,
    Specular, Gloss, Cavity, Height, Bump
};

Role RoleOf(const std::string& token) {
    if (Is(token, {"diff", "diffuse", "albedo", "basecolor", "color", "col"})) return Role::BaseColor;
    if (Is(token, {"nor", "normal", "nrm", "normals"})) return Role::Normal;
    if (Is(token, {"rough", "roughness"})) return Role::Roughness;
    if (Is(token, {"metal", "metallic", "metalness"})) return Role::Metallic;
    if (Is(token, {"ao", "occlusion"})) return Role::AO;
    if (Is(token, {"arm", "orm"})) return Role::Packed;
    if (Is(token, {"emiss", "emissive", "emission"})) return Role::Emissive;
    if (Is(token, {"opacity", "mask", "alpha"})) return Role::Opacity;
    if (Is(token, {"spec", "specular"})) return Role::Specular;
    if (Is(token, {"gloss", "glossiness"})) return Role::Gloss;
    if (Is(token, {"cavity"})) return Role::Cavity;
    if (Is(token, {"disp", "displacement", "height"})) return Role::Height;
    if (Is(token, {"bump"})) return Role::Bump;
    return Role::None;
}

void SetTexture(Material& m, MaterialParameter p, const std::string& path, TextureChannel channel) {
    MaterialInput& in = m.inputs[static_cast<usize>(p)];
    in.texture = path;
    in.channel = channel;
    in.tint = {1.0f, 1.0f, 1.0f, 1.0f};
}

}  // namespace

MaterialFromTexturesResult BuildMaterialFromTextures(
    const std::vector<std::string>& textureVirtualPaths) {
    MaterialFromTexturesResult r;
    r.material = Material::MakeDefault();
    std::string prefix;
    // A gloss map only stands in for roughness when the set has none.
    bool hasRoughness = false;
    for (const std::string& path : textureVirtualPaths) {
        const std::vector<std::string> tokens = Tokens(path);
        for (usize i = tokens.size(); i-- > 0;) {
            const Role role = RoleOf(tokens[i]);
            if (role == Role::None) continue;
            hasRoughness = hasRoughness || role == Role::Roughness || role == Role::Packed;
            break;
        }
    }
    for (const std::string& path : textureVirtualPaths) {
        const std::vector<std::string> tokens = Tokens(path);
        Role role = Role::None;
        usize roleAt = tokens.size();
        // The last role token decides ("rough_plaster_diff" is a color map;
        // earlier words belong to the asset's name).
        for (usize i = tokens.size(); i-- > 0;) {
            role = RoleOf(tokens[i]);
            if (role != Role::None) {
                roleAt = i;
                break;
            }
        }
        Material& m = r.material;
        switch (role) {
            case Role::BaseColor: SetTexture(m, MaterialParameter::BaseColor, path, TextureChannel::RGB); break;
            case Role::Normal: {
                SetTexture(m, MaterialParameter::Normal, path, TextureChannel::RGB);
                bool dx = false;
                for (const std::string& t : tokens) dx = dx || Is(t, {"dx", "directx"});
                m.inputs[static_cast<usize>(MaterialParameter::Normal)].flipGreen = dx;
                break;
            }
            case Role::Roughness: SetTexture(m, MaterialParameter::Roughness, path, TextureChannel::R); break;
            case Role::Metallic: SetTexture(m, MaterialParameter::Metallic, path, TextureChannel::R); break;
            case Role::AO: SetTexture(m, MaterialParameter::AmbientOcclusion, path, TextureChannel::R); break;
            case Role::Packed:
                SetTexture(m, MaterialParameter::AmbientOcclusion, path, TextureChannel::R);
                SetTexture(m, MaterialParameter::Roughness, path, TextureChannel::G);
                SetTexture(m, MaterialParameter::Metallic, path, TextureChannel::B);
                break;
            case Role::Emissive: SetTexture(m, MaterialParameter::EmissiveColor, path, TextureChannel::RGB); break;
            case Role::Opacity:
                SetTexture(m, MaterialParameter::OpacityMask, path, TextureChannel::R);
                m.settings.blendMode = BlendMode::Masked;
                break;
            case Role::Specular: SetTexture(m, MaterialParameter::Specular, path, TextureChannel::R); break;
            case Role::Gloss:
                if (hasRoughness) {
                    r.redundant.push_back(path);
                    continue;
                }
                SetTexture(m, MaterialParameter::Roughness, path, TextureChannel::R);
                m.inputs[static_cast<usize>(MaterialParameter::Roughness)].invert = true;
                break;
            case Role::Cavity: SetTexture(m, MaterialParameter::Cavity, path, TextureChannel::R); break;
            case Role::Height: SetTexture(m, MaterialParameter::Height, path, TextureChannel::R); break;
            case Role::Bump: SetTexture(m, MaterialParameter::Bump, path, TextureChannel::R); break;
            case Role::None:
                r.ignored.push_back(path);
                continue;
        }
        // The material is named after the shared prefix (tokens before the
        // role), minus a leading texture "T" prefix.
        if (prefix.empty()) {
            usize first = 0;
            if (roleAt > 1 && Is(tokens[0], {"t", "tex"})) first = 1;
            for (usize i = first; i < roleAt; ++i) {
                if (!prefix.empty()) prefix += "_";
                prefix += tokens[i];
            }
        }
    }
    r.suggestedName = "M_" + (prefix.empty() ? std::string("NewMaterial") : prefix);
    r.material.name = r.suggestedName;
    return r;
}

GraphMaterialFromTexturesResult BuildGraphMaterialFromTextures(
    const std::vector<std::string>& textureVirtualPaths) {
    // Reuse the detection (roles, naming, redundant/ignored reporting), then
    // turn the resolved inputs into a clean node graph.
    const MaterialFromTexturesResult base = BuildMaterialFromTextures(textureVirtualPaths);

    GraphMaterialFromTexturesResult r;
    r.ignored = base.ignored;
    r.redundant = base.redundant;
    r.suggestedName = base.suggestedName;

    GraphMaterial& gm = r.material;
    gm.name = base.suggestedName;
    gm.settings.blendMode = base.material.settings.blendMode;
    gm.settings.shadingModel = base.material.settings.shadingModel;
    gm.settings.twoSided = base.material.settings.twoSided;
    gm.settings.opacityMaskClip = base.material.settings.opacityMaskClip;

    Graph& g = gm.graph;
    const NodeId output = g.OutputNode();
    if (MaterialGraph::Node* out = g.Find(output)) out->position = {280.0f, 0.0f};

    // One sample node per unique texture file, so an ARM/ORM map is a single
    // node feeding AO, Roughness and Metallic.
    std::unordered_map<std::string, NodeId> sampleOf;
    f32 y = -240.0f;
    for (const OutputWire& w : kWires) {
        const MaterialInput& in = base.material.Input(w.parameter);
        if (in.texture.empty()) continue;

        NodeId sample;
        if (const auto it = sampleOf.find(in.texture); it != sampleOf.end()) {
            sample = it->second;
        } else {
            const i64 sampler = (w.parameter == MaterialParameter::BaseColor ||
                                 w.parameter == MaterialParameter::EmissiveColor)
                                    ? kSamplerColor
                                : (w.parameter == MaterialParameter::Normal) ? kSamplerNormal
                                                                             : kSamplerLinear;
            sample = g.AddNode("TextureSampleParameter2D", {-420.0f, y});
            y += 230.0f;
            if (MaterialGraph::Node* n = g.Find(sample)) {
                n->properties["name"] = PropertyValue(ParameterDisplayName(w.parameter) + std::string(" Texture"));
                n->properties["texture"] = PropertyValue(in.texture);
                n->properties["sampler"] = PropertyValue(sampler);
            }
            sampleOf[in.texture] = sample;
        }

        NodeId from = sample;
        u32 fromPin = w.color ? kPinRGB : ScalarChannelPin(in.channel);
        if (in.invert) {  // e.g. a gloss map standing in for roughness
            const NodeId oneMinus = g.AddNode("OneMinus", {-150.0f, y - 230.0f});
            g.Connect({from, fromPin}, {oneMinus, 0}, nullptr);
            from = oneMinus;
            fromPin = 0;
        }
        g.Connect({from, fromPin}, {output, OutputPin(w.pin)}, nullptr);
    }
    return r;
}

}  // namespace Luma::Material
