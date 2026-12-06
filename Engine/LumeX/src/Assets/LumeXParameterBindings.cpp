#include "Luma/LumeX/Assets/LumeXParameterBindings.h"

#include <algorithm>
#include <type_traits>
#include <variant>

namespace Luma::LumeX {

namespace {

// A bound parameter value normalized to up to four components. Scalars apply
// uniformly to every component of a vector property.
struct BindValue {
    f32 c[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    bool scalar = true;
    f32 Get(int i) const { return scalar ? c[0] : c[std::clamp(i, 0, 3)]; }
};

bool ToBindValue(const ParameterValue& p, BindValue& out) {
    if (const auto* f = std::get_if<f32>(&p)) { out.c[0] = *f; out.scalar = true; return true; }
    if (const auto* i = std::get_if<i32>(&p)) { out.c[0] = static_cast<f32>(*i); out.scalar = true; return true; }
    if (const auto* b = std::get_if<bool>(&p)) { out.c[0] = *b ? 1.0f : 0.0f; out.scalar = true; return true; }
    if (const auto* v = std::get_if<Math::Vec2>(&p)) {
        out = BindValue{{v->x, v->y, 0.0f, 0.0f}, false};
        return true;
    }
    if (const auto* v = std::get_if<Math::Vec3>(&p)) {
        out = BindValue{{v->x, v->y, v->z, 0.0f}, false};
        return true;
    }
    if (const auto* v = std::get_if<Math::Vec4>(&p)) {
        out = BindValue{{v->x, v->y, v->z, v->w}, false};
        return true;
    }
    return false;
}

void ApplyOp(f32& target, f32 raw, const LumeXParameterBinding& b) {
    const f32 v = raw * b.scale + b.offset;
    switch (b.op) {
        case LumeXBindingOp::Multiply: target *= v; break;
        case LumeXBindingOp::Add: target += v; break;
        case LumeXBindingOp::Set: target = v; break;
    }
}

void ApplyVec2(Math::Vec2& t, const BindValue& v, const LumeXParameterBinding& b) {
    ApplyOp(t.x, v.Get(0), b);
    ApplyOp(t.y, v.Get(1), b);
}

void ApplyVec3(Math::Vec3& t, const BindValue& v, const LumeXParameterBinding& b) {
    ApplyOp(t.x, v.Get(0), b);
    ApplyOp(t.y, v.Get(1), b);
    ApplyOp(t.z, v.Get(2), b);
}

void ApplyRgb(Math::Vec4& t, const BindValue& v, const LumeXParameterBinding& b) {
    ApplyOp(t.x, v.Get(0), b);
    ApplyOp(t.y, v.Get(1), b);
    ApplyOp(t.z, v.Get(2), b);
}

using ApplyFn = void (*)(LumeXEmitterAsset&, const BindValue&, const LumeXParameterBinding&);

struct PropertyEntry {
    LumeXBindableProperty info;
    ApplyFn apply;
};

#define LUMEX_SCALAR(KEY, LABEL, CAT, FIELD)                                                   \
    PropertyEntry{{KEY, LABEL, CAT, LumeXBindableKind::Scalar},                                \
                  [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) { \
                      ApplyOp(e.FIELD, v.Get(0), b);                                           \
                  }}

#define LUMEX_VEC3(KEY, LABEL, CAT, FIELD)                                                     \
    PropertyEntry{{KEY, LABEL, CAT, LumeXBindableKind::Vector},                                \
                  [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) { \
                      ApplyVec3(e.FIELD, v, b);                                                \
                  }}

const std::vector<PropertyEntry>& Catalogue() {
    static const std::vector<PropertyEntry> entries = {
        // Spawn
        LUMEX_SCALAR("spawnRate", "Spawn Rate", "Spawn", spawnRate),
        LUMEX_SCALAR("startDelay", "Start Delay", "Spawn", startDelay),
        PropertyEntry{{"lifetime", "Lifetime", "Spawn", LumeXBindableKind::Scalar},
                      [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) {
                          ApplyOp(e.lifetimeMin, v.Get(0), b);
                          ApplyOp(e.lifetimeMax, v.Get(0), b);
                          e.lifetimeMin = std::max(0.001f, e.lifetimeMin);
                          e.lifetimeMax = std::max(e.lifetimeMin, e.lifetimeMax);
                      }},
        // Shape
        LUMEX_SCALAR("shapeRadius", "Shape Radius", "Shape", shapeRadius),
        LUMEX_SCALAR("shapeInnerRadius", "Shape Inner Radius", "Shape", shapeInnerRadius),
        LUMEX_SCALAR("coneAngle", "Cone Angle", "Shape", coneAngleDeg),
        LUMEX_VEC3("shapeExtents", "Shape Extents", "Shape", shapeExtents),
        // Initialization
        PropertyEntry{{"spriteSize", "Sprite Size", "Initialization", LumeXBindableKind::Scalar},
                      [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) {
                          ApplyVec2(e.spriteSizeMin, v, b);
                          ApplyVec2(e.spriteSizeMax, v, b);
                      }},
        PropertyEntry{{"velocity", "Velocity", "Initialization", LumeXBindableKind::Vector},
                      [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) {
                          ApplyVec3(e.velocityMin, v, b);
                          ApplyVec3(e.velocityMax, v, b);
                      }},
        PropertyEntry{{"velocityUp", "Upward Velocity", "Initialization", LumeXBindableKind::Scalar},
                      [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) {
                          ApplyOp(e.velocityMin.y, v.Get(0), b);
                          ApplyOp(e.velocityMax.y, v.Get(0), b);
                      }},
        PropertyEntry{{"color", "Color", "Initialization", LumeXBindableKind::Color},
                      [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) {
                          ApplyRgb(e.colorStart, v, b);
                          ApplyRgb(e.colorEnd, v, b);
                          for (auto& stop : e.colorGradient.stops) ApplyRgb(stop.color, v, b);
                      }},
        // Forces
        LUMEX_VEC3("gravity", "Gravity / Buoyancy", "Forces", gravity),
        PropertyEntry{{"buoyancy", "Buoyancy (Gravity Y)", "Forces", LumeXBindableKind::Scalar},
                      [](LumeXEmitterAsset& e, const BindValue& v, const LumeXParameterBinding& b) {
                          ApplyOp(e.gravity.y, v.Get(0), b);
                      }},
        LUMEX_VEC3("wind", "Wind", "Forces", wind),
        LUMEX_SCALAR("drag", "Drag", "Forces", drag),
        LUMEX_SCALAR("curlNoise.amplitude", "Turbulence Strength", "Forces", curlNoiseAmplitude),
        LUMEX_SCALAR("curlNoise.frequency", "Turbulence Frequency", "Forces", curlNoiseFrequency),
        LUMEX_SCALAR("curlNoise.speed", "Turbulence Speed", "Forces", curlNoiseSpeed),
        LUMEX_SCALAR("vortexStrength", "Vortex Strength", "Forces", vortexStrength),
        LUMEX_SCALAR("radialForce", "Radial Force", "Forces", radialForceStrength),
        // Volumetric renderer
        LUMEX_SCALAR("volumetric.density", "Volumetric Density", "Volumetric", volumetricDensityMultiplier),
        LUMEX_SCALAR("volumetric.radius", "Volumetric Radius", "Volumetric", volumetricRadiusMultiplier),
        LUMEX_SCALAR("volumetric.emission", "Volumetric Emission", "Volumetric", volumetricEmissionMultiplier),
        LUMEX_SCALAR("volumetric.temperature", "Volumetric Temperature", "Volumetric", volumetricTemperatureScale),
        LUMEX_SCALAR("volumetric.noiseStrength", "Volumetric Detail Strength", "Volumetric", volumetricNoiseStrength),
        LUMEX_SCALAR("volumetric.noiseFrequency", "Volumetric Detail Frequency", "Volumetric", volumetricNoiseFrequency),
        LUMEX_SCALAR("volumetric.scattering", "Volumetric Scattering", "Volumetric", volumetricScatteringStrength),
        LUMEX_SCALAR("volumetric.absorption", "Volumetric Absorption", "Volumetric", volumetricAbsorptionStrength),
        LUMEX_SCALAR("volumetric.anisotropy", "Volumetric Phase Anisotropy", "Volumetric", volumetricAnisotropy),
        LUMEX_VEC3("volumetric.shape", "Volumetric Shape Scale", "Volumetric", volumetricAnisotropicScale),
    };
    return entries;
}

#undef LUMEX_SCALAR
#undef LUMEX_VEC3

const PropertyEntry* FindEntry(std::string_view name) {
    for (const auto& e : Catalogue())
        if (e.info.name == name) return &e;
    return nullptr;
}

}  // namespace

const std::vector<LumeXBindableProperty>& LumeXBindableProperties() {
    static const std::vector<LumeXBindableProperty> props = [] {
        std::vector<LumeXBindableProperty> out;
        for (const auto& e : Catalogue()) out.push_back(e.info);
        return out;
    }();
    return props;
}

bool IsLumeXBindableProperty(std::string_view name) { return FindEntry(name) != nullptr; }

std::vector<LumeXEmitterAsset> ResolveLumeXEmitters(
    const LumeXSystemAsset& asset, const std::unordered_map<std::string, ParameterValue>& values) {
    std::vector<LumeXEmitterAsset> out = asset.emitters;
    for (const auto& binding : asset.parameterBindings) {
        const PropertyEntry* entry = FindEntry(binding.property);
        if (!entry) continue;
        const ParameterValue* source = nullptr;
        if (auto it = values.find(binding.parameter); it != values.end()) source = &it->second;
        else if (auto dit = asset.userParameters.find(binding.parameter); dit != asset.userParameters.end())
            source = &dit->second;
        BindValue value;
        if (!source || !ToBindValue(*source, value)) continue;
        for (auto& emitter : out) {
            if (!binding.emitterId.empty() && emitter.id != binding.emitterId) continue;
            entry->apply(emitter, value, binding);
        }
    }
    return out;
}

bool LumeXParameterIsBound(const LumeXSystemAsset& asset, std::string_view parameter) {
    return std::any_of(asset.parameterBindings.begin(), asset.parameterBindings.end(),
                       [&](const LumeXParameterBinding& b) { return b.parameter == parameter; });
}

const LumeXUserParameterInfo* FindLumeXUserParameterInfo(const LumeXSystemAsset& asset,
                                                         std::string_view name) {
    for (const auto& info : asset.userParameterInfo)
        if (info.name == name) return &info;
    return nullptr;
}

bool LumeXParameterValuesEqual(const ParameterValue& a, const ParameterValue& b) {
    if (a.index() != b.index()) return false;
    return std::visit(
        [&](const auto& av) -> bool {
            using T = std::decay_t<decltype(av)>;
            const T& bv = std::get<T>(b);
            if constexpr (std::is_same_v<T, Math::Vec2>) return av.x == bv.x && av.y == bv.y;
            else if constexpr (std::is_same_v<T, Math::Vec3>)
                return av.x == bv.x && av.y == bv.y && av.z == bv.z;
            else if constexpr (std::is_same_v<T, Math::Vec4>)
                return av.x == bv.x && av.y == bv.y && av.z == bv.z && av.w == bv.w;
            else return av == bv;
        },
        a);
}

}  // namespace Luma::LumeX
