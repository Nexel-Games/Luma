#include "Luma/LumeX/Assets/LumeXAssets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "Luma/Math/Noise.h"
#include "Luma/Serialization/Json.h"

namespace Luma::LumeX {

namespace {
SerialValue Vec2ToSerial(const Math::Vec2& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    return a;
}
SerialValue Vec3ToSerial(const Math::Vec3& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    a.PushBack(static_cast<f64>(v.z));
    return a;
}
SerialValue Vec4ToSerial(const Math::Vec4& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    a.PushBack(static_cast<f64>(v.z));
    a.PushBack(static_cast<f64>(v.w));
    return a;
}

Math::Vec2 SerialToVec2(const SerialValue& s, Math::Vec2 def) {
    if (!s.IsArray() || s.Size() < 2) return def;
    return {static_cast<f32>(s.At(0).AsFloat(def.x)), static_cast<f32>(s.At(1).AsFloat(def.y))};
}
Math::Vec3 SerialToVec3(const SerialValue& s, Math::Vec3 def) {
    if (!s.IsArray() || s.Size() < 3) return def;
    return {static_cast<f32>(s.At(0).AsFloat(def.x)),
            static_cast<f32>(s.At(1).AsFloat(def.y)),
            static_cast<f32>(s.At(2).AsFloat(def.z))};
}
Math::Vec4 SerialToVec4(const SerialValue& s, Math::Vec4 def) {
    if (!s.IsArray() || s.Size() < 4) return def;
    return {static_cast<f32>(s.At(0).AsFloat(def.x)),
            static_cast<f32>(s.At(1).AsFloat(def.y)),
            static_cast<f32>(s.At(2).AsFloat(def.z)),
            static_cast<f32>(s.At(3).AsFloat(def.w))};
}
const SerialValue& GetField(const SerialValue& obj, std::string_view key) {
    static const SerialValue kNull;
    if (const auto* v = obj.Find(key)) return *v;
    return kNull;
}

SerialValue CurveToSerial(const LumeXCurve& curve) {
    SerialValue a = SerialValue::MakeArray();
    for (const auto& k : curve.keys) {
        SerialValue ko = SerialValue::MakeObject();
        ko["time"] = static_cast<f64>(k.time);
        ko["value"] = static_cast<f64>(k.value);
        a.PushBack(std::move(ko));
    }
    return a;
}

LumeXCurve SerialToCurve(const SerialValue& s) {
    LumeXCurve curve;
    if (!s.IsArray()) return curve;
    for (const auto& ko : s.Elements()) {
        if (!ko.IsObject()) continue;
        curve.keys.push_back({static_cast<f32>(GetField(ko, "time").AsFloat(0.0)),
                              static_cast<f32>(GetField(ko, "value").AsFloat(1.0))});
    }
    curve.SortKeys();
    return curve;
}

SerialValue GradientToSerial(const LumeXGradient& gradient) {
    SerialValue a = SerialValue::MakeArray();
    for (const auto& stop : gradient.stops) {
        SerialValue so = SerialValue::MakeObject();
        so["time"] = static_cast<f64>(stop.time);
        so["color"] = Vec4ToSerial(stop.color);
        a.PushBack(std::move(so));
    }
    return a;
}

LumeXGradient SerialToGradient(const SerialValue& s) {
    LumeXGradient gradient;
    if (!s.IsArray()) return gradient;
    for (const auto& so : s.Elements()) {
        if (!so.IsObject()) continue;
        gradient.stops.push_back({static_cast<f32>(GetField(so, "time").AsFloat(0.0)),
                                  SerialToVec4(GetField(so, "color"), Math::Vec4{1, 1, 1, 1})});
    }
    gradient.SortStops();
    return gradient;
}

SerialValue ParameterToSerial(const ParameterValue& value) {
    SerialValue obj = SerialValue::MakeObject();
    if (const auto* f = std::get_if<f32>(&value)) {
        obj["type"] = "float";
        obj["value"] = static_cast<f64>(*f);
    } else if (const auto* i = std::get_if<i32>(&value)) {
        obj["type"] = "int";
        obj["value"] = static_cast<i64>(*i);
    } else if (const auto* b = std::get_if<bool>(&value)) {
        obj["type"] = "bool";
        obj["value"] = *b;
    } else if (const auto* v2 = std::get_if<Math::Vec2>(&value)) {
        obj["type"] = "vec2";
        obj["value"] = Vec2ToSerial(*v2);
    } else if (const auto* v3 = std::get_if<Math::Vec3>(&value)) {
        obj["type"] = "vec3";
        obj["value"] = Vec3ToSerial(*v3);
    } else if (const auto* v4 = std::get_if<Math::Vec4>(&value)) {
        obj["type"] = "vec4";
        obj["value"] = Vec4ToSerial(*v4);
    } else if (const auto* s = std::get_if<std::string>(&value)) {
        obj["type"] = "string";
        obj["value"] = *s;
    }
    return obj;
}

ParameterValue SerialToParameter(const SerialValue& obj) {
    const std::string type = GetField(obj, "type").AsString("float");
    const SerialValue& value = GetField(obj, "value");
    if (type == "int") return static_cast<i32>(value.AsInt(0));
    if (type == "bool") return value.AsBool(false);
    if (type == "vec2") return SerialToVec2(value, Math::Vec2{});
    if (type == "vec3") return SerialToVec3(value, Math::Vec3{});
    if (type == "vec4") return SerialToVec4(value, Math::Vec4{1, 1, 1, 1});
    if (type == "string") return value.AsString("");
    return static_cast<f32>(value.AsFloat(0.0));
}

}  // namespace

void LumeXCurve::SortKeys() {
    std::sort(keys.begin(), keys.end(),
              [](const LumeXCurveKey& a, const LumeXCurveKey& b) { return a.time < b.time; });
}

f32 LumeXCurve::Evaluate(f32 t) const {
    if (keys.empty()) return 1.0f;
    if (keys.size() == 1) return keys.front().value;
    if (t <= keys.front().time) return keys.front().value;
    if (t >= keys.back().time) return keys.back().value;
    for (usize i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].time) {
            const auto& a = keys[i - 1];
            const auto& b = keys[i];
            const f32 span = b.time - a.time;
            const f32 f = span > 1e-6f ? (t - a.time) / span : 0.0f;
            return a.value + (b.value - a.value) * f;
        }
    }
    return keys.back().value;
}

LumeXCurve LumeXCurve::Constant(f32 value) {
    LumeXCurve c;
    c.keys.push_back({0.0f, value});
    return c;
}

LumeXCurve LumeXCurve::Linear(f32 startValue, f32 endValue) {
    LumeXCurve c;
    c.keys.push_back({0.0f, startValue});
    c.keys.push_back({1.0f, endValue});
    return c;
}

void LumeXGradient::SortStops() {
    std::sort(stops.begin(), stops.end(),
              [](const LumeXColorStop& a, const LumeXColorStop& b) { return a.time < b.time; });
}

Math::Vec4 LumeXGradient::Evaluate(f32 t) const {
    if (stops.empty()) return Math::Vec4{1, 1, 1, 1};
    if (stops.size() == 1) return stops.front().color;
    if (t <= stops.front().time) return stops.front().color;
    if (t >= stops.back().time) return stops.back().color;
    for (usize i = 1; i < stops.size(); ++i) {
        if (t <= stops[i].time) {
            const auto& a = stops[i - 1];
            const auto& b = stops[i];
            const f32 span = b.time - a.time;
            const f32 f = span > 1e-6f ? (t - a.time) / span : 0.0f;
            return a.color + (b.color - a.color) * f;
        }
    }
    return stops.back().color;
}

LumeXGradient LumeXGradient::TwoColor(const Math::Vec4& start, const Math::Vec4& end) {
    LumeXGradient g;
    g.stops.push_back({0.0f, start});
    g.stops.push_back({1.0f, end});
    return g;
}

SerialValue LumeXSystemAsset::Serialize() const {
    SerialValue root = SerialValue::MakeObject();
    root["version"] = static_cast<i64>(version);
    root["name"] = name;
    root["warmupTime"] = static_cast<f64>(warmupTime);
    root["fixedTimestep"] = static_cast<f64>(fixedTimestep);
    root["maxSubsteps"] = static_cast<i64>(maxSubsteps);
    root["deterministic"] = deterministic;
    root["randomSeed"] = static_cast<i64>(randomSeed);

    SerialValue ems = SerialValue::MakeArray();
    for (const auto& e : emitters) {
        SerialValue eo = SerialValue::MakeObject();
        eo["version"] = static_cast<i64>(e.version);
        eo["id"] = e.id;
        eo["name"] = e.name;
        eo["enabled"] = e.enabled;
        eo["simTarget"] = static_cast<i64>(e.simTarget);
        eo["simSpace"] = static_cast<i64>(e.simSpace);
        eo["maxParticles"] = static_cast<i64>(e.maxParticles);
        eo["duration"] = static_cast<f64>(e.duration);
        eo["looping"] = e.looping;
        eo["startDelay"] = static_cast<f64>(e.startDelay);
        eo["spawnRate"] = static_cast<f64>(e.spawnRate);
        eo["spawnProbability"] = static_cast<f64>(e.spawnProbability);
        eo["shape"] = static_cast<i64>(e.shape);
        eo["shapeExtents"] = Vec3ToSerial(e.shapeExtents);
        eo["shapeRadius"] = static_cast<f64>(e.shapeRadius);
        eo["coneAngleDeg"] = static_cast<f64>(e.coneAngleDeg);
        eo["surfaceOnly"] = e.surfaceOnly;
        eo["lifetimeMin"] = static_cast<f64>(e.lifetimeMin);
        eo["lifetimeMax"] = static_cast<f64>(e.lifetimeMax);
        eo["velocityMin"] = Vec3ToSerial(e.velocityMin);
        eo["velocityMax"] = Vec3ToSerial(e.velocityMax);
        eo["colorStart"] = Vec4ToSerial(e.colorStart);
        eo["colorEnd"] = Vec4ToSerial(e.colorEnd);
        eo["spriteSizeMin"] = Vec2ToSerial(e.spriteSizeMin);
        eo["spriteSizeMax"] = Vec2ToSerial(e.spriteSizeMax);
        eo["gravity"] = Vec3ToSerial(e.gravity);
        eo["wind"] = Vec3ToSerial(e.wind);
        eo["drag"] = static_cast<f64>(e.drag);
        eo["curlNoiseAmplitude"] = static_cast<f64>(e.curlNoiseAmplitude);
        eo["curlNoiseFrequency"] = static_cast<f64>(e.curlNoiseFrequency);
        eo["curlNoiseOctaves"] = static_cast<i64>(e.curlNoiseOctaves);
        eo["vectorFieldPath"] = e.vectorFieldPath;
        eo["vectorFieldIntensity"] = static_cast<f64>(e.vectorFieldIntensity);
        eo["vectorFieldTightness"] = static_cast<f64>(e.vectorFieldTightness);
        eo["vortexStrength"] = static_cast<f64>(e.vortexStrength);
        eo["enablePlaneCollision"] = e.enablePlaneCollision;
        eo["collisionPlaneY"] = static_cast<f64>(e.collisionPlaneY);
        eo["collisionRestitution"] = static_cast<f64>(e.collisionRestitution);
        eo["killOnCollision"] = e.killOnCollision;
        eo["renderer"] = static_cast<i64>(e.renderer);
        eo["materialPath"] = e.materialPath;
        eo["meshPath"] = e.meshPath;
        eo["overflowPolicy"] = static_cast<i64>(e.overflowPolicy);
        eo["shapeInnerRadius"] = static_cast<f64>(e.shapeInnerRadius);
        eo["radialForceStrength"] = static_cast<f64>(e.radialForceStrength);
        eo["collisionFriction"] = static_cast<f64>(e.collisionFriction);
        eo["flipbookCols"] = static_cast<i64>(e.flipbookCols);
        eo["flipbookRows"] = static_cast<i64>(e.flipbookRows);
        eo["flipbookFps"] = static_cast<f64>(e.flipbookFps);
        eo["rotation3DMinDeg"] = Vec3ToSerial(e.rotation3DMinDeg);
        eo["rotation3DMaxDeg"] = Vec3ToSerial(e.rotation3DMaxDeg);
        eo["angularVelocityMinDeg"] = Vec3ToSerial(e.angularVelocityMinDeg);
        eo["angularVelocityMaxDeg"] = Vec3ToSerial(e.angularVelocityMaxDeg);
        eo["meshCastShadows"] = e.meshCastShadows;
        eo["meshReceiveLighting"] = e.meshReceiveLighting;
        eo["volumetricDensityMultiplier"] = static_cast<f64>(e.volumetricDensityMultiplier);
        eo["volumetricRadiusMultiplier"] = static_cast<f64>(e.volumetricRadiusMultiplier);
        eo["volumetricDensityFalloff"] = static_cast<i64>(e.volumetricDensityFalloff);
        eo["volumetricResolution"] = static_cast<i64>(e.volumetricResolution);
        eo["volumetricRayMarchSteps"] = static_cast<i64>(e.volumetricRayMarchSteps);
        eo["volumetricMaxRayDistance"] = static_cast<f64>(e.volumetricMaxRayDistance);
        eo["volumetricScatteringStrength"] = static_cast<f64>(e.volumetricScatteringStrength);
        eo["volumetricAbsorptionStrength"] = static_cast<f64>(e.volumetricAbsorptionStrength);
        eo["volumetricEmissionMultiplier"] = static_cast<f64>(e.volumetricEmissionMultiplier);
        eo["volumetricAnisotropy"] = static_cast<f64>(e.volumetricAnisotropy);
        eo["volumetricShadowQuality"] = static_cast<i64>(e.volumetricShadowQuality);
        eo["volumetricNoiseStrength"] = static_cast<f64>(e.volumetricNoiseStrength);
        eo["volumetricNoiseFrequency"] = static_cast<f64>(e.volumetricNoiseFrequency);
        eo["volumetricTemporalAccumulation"] = e.volumetricTemporalAccumulation;
        eo["volumetricRenderingQuality"] = static_cast<i64>(e.volumetricRenderingQuality);
        eo["volumetricDistanceLod"] = e.volumetricDistanceLod;
        eo["volumetricLodDistance"] = static_cast<f64>(e.volumetricLodDistance);
        eo["volumetricAnisotropicScale"] = Vec3ToSerial(e.volumetricAnisotropicScale);
        eo["volumetricTemperatureScale"] = static_cast<f64>(e.volumetricTemperatureScale);
        SerialValue bursts = SerialValue::MakeArray();
        for (const auto& b : e.bursts) {
            SerialValue bo = SerialValue::MakeObject();
            bo["time"] = static_cast<f64>(b.timeSeconds);
            bo["count"] = static_cast<i64>(b.count);
            bo["repeatCount"] = static_cast<i64>(b.repeatCount);
            bo["repeatInterval"] = static_cast<f64>(b.repeatInterval);
            bursts.PushBack(std::move(bo));
        }
        eo["bursts"] = std::move(bursts);
        SerialValue mods = SerialValue::MakeArray();
        for (const auto& m : e.modules) {
            SerialValue mo = SerialValue::MakeObject();
            mo["type"] = m.type;
            mo["enabled"] = m.enabled;
            SerialValue vals = SerialValue::MakeObject();
            for (const auto& [key, value] : m.values) vals[key] = static_cast<f64>(value);
            mo["values"] = std::move(vals);
            mods.PushBack(std::move(mo));
        }
        eo["modules"] = std::move(mods);
        eo["generateDeathEvents"] = e.generateDeathEvents;
        eo["generateCollisionEvents"] = e.generateCollisionEvents;
        eo["generateSpawnEvents"] = e.generateSpawnEvents;
        SerialValue handlers = SerialValue::MakeArray();
        for (const auto& h : e.eventHandlers) {
            SerialValue ho = SerialValue::MakeObject();
            ho["eventType"] = static_cast<i64>(h.eventType);
            ho["sourceEmitterId"] = h.sourceEmitterId;
            ho["spawnCountMin"] = static_cast<i64>(h.spawnCountMin);
            ho["spawnCountMax"] = static_cast<i64>(h.spawnCountMax);
            ho["inheritVelocity"] = static_cast<f64>(h.inheritVelocity);
            ho["inheritPositionJitter"] = static_cast<f64>(h.inheritPositionJitter);
            ho["maxEventsPerFrame"] = static_cast<i64>(h.maxEventsPerFrame);
            ho["enabled"] = h.enabled;
            handlers.PushBack(std::move(ho));
        }
        eo["eventHandlers"] = std::move(handlers);
        eo["sizeCurve"] = CurveToSerial(e.sizeCurve);
        eo["alphaCurve"] = CurveToSerial(e.alphaCurve);
        eo["colorGradient"] = GradientToSerial(e.colorGradient);
        eo["densityCurve"] = CurveToSerial(e.densityCurve);
        eo["emissionCurve"] = CurveToSerial(e.emissionCurve);
        eo["temperatureCurve"] = CurveToSerial(e.temperatureCurve);
        ems.PushBack(std::move(eo));
    }
    root["emitters"] = std::move(ems);

    SerialValue params = SerialValue::MakeObject();
    for (const auto& [key, value] : userParameters) params[key] = ParameterToSerial(value);
    root["userParameters"] = std::move(params);
    return root;
}

bool LumeXSystemAsset::Deserialize(const SerialValue& root, LumeXSystemAsset& out) {
    if (!root.IsObject()) return false;
    out = LumeXSystemAsset{};
    out.version = static_cast<u32>(GetField(root, "version").AsInt(1));
    out.name = GetField(root, "name").AsString("LumeXSystem");
    out.warmupTime = static_cast<f32>(GetField(root, "warmupTime").AsFloat(0.0));
    out.fixedTimestep = static_cast<f32>(GetField(root, "fixedTimestep").AsFloat(1.0 / 60.0));
    out.maxSubsteps = static_cast<u32>(GetField(root, "maxSubsteps").AsInt(4));
    out.deterministic = GetField(root, "deterministic").AsBool(false);
    out.randomSeed = static_cast<u32>(GetField(root, "randomSeed").AsInt(1337));

    const auto& ems = GetField(root, "emitters");
    if (ems.IsArray()) {
        for (const auto& eo : ems.Elements()) {
            if (!eo.IsObject()) continue;
            LumeXEmitterAsset e;
            e.version = static_cast<u32>(GetField(eo, "version").AsInt(1));
            e.id = GetField(eo, "id").AsString("Emitter_0");
            e.name = GetField(eo, "name").AsString("MainEmitter");
            e.enabled = GetField(eo, "enabled").AsBool(true);
            e.simTarget = static_cast<SimulationTarget>(GetField(eo, "simTarget").AsInt(0));
            e.simSpace = static_cast<SimulationSpace>(GetField(eo, "simSpace").AsInt(1));
            e.maxParticles = static_cast<u32>(GetField(eo, "maxParticles").AsInt(4096));
            e.duration = static_cast<f32>(GetField(eo, "duration").AsFloat(5.0));
            e.looping = GetField(eo, "looping").AsBool(true);
            e.startDelay = static_cast<f32>(GetField(eo, "startDelay").AsFloat(0.0));
            e.spawnRate = static_cast<f32>(GetField(eo, "spawnRate").AsFloat(25.0));
            e.spawnProbability = static_cast<f32>(GetField(eo, "spawnProbability").AsFloat(1.0));
            e.shape = static_cast<EmitterShape>(GetField(eo, "shape").AsInt(0));
            e.shapeExtents = SerialToVec3(GetField(eo, "shapeExtents"), e.shapeExtents);
            e.shapeRadius = static_cast<f32>(GetField(eo, "shapeRadius").AsFloat(0.5));
            e.coneAngleDeg = static_cast<f32>(GetField(eo, "coneAngleDeg").AsFloat(25.0));
            e.surfaceOnly = GetField(eo, "surfaceOnly").AsBool(false);
            e.lifetimeMin = static_cast<f32>(GetField(eo, "lifetimeMin").AsFloat(1.0));
            e.lifetimeMax = static_cast<f32>(GetField(eo, "lifetimeMax").AsFloat(2.0));
            e.velocityMin = SerialToVec3(GetField(eo, "velocityMin"), e.velocityMin);
            e.velocityMax = SerialToVec3(GetField(eo, "velocityMax"), e.velocityMax);
            e.colorStart = SerialToVec4(GetField(eo, "colorStart"), e.colorStart);
            e.colorEnd = SerialToVec4(GetField(eo, "colorEnd"), e.colorEnd);
            e.spriteSizeMin = SerialToVec2(GetField(eo, "spriteSizeMin"), e.spriteSizeMin);
            e.spriteSizeMax = SerialToVec2(GetField(eo, "spriteSizeMax"), e.spriteSizeMax);
            e.gravity = SerialToVec3(GetField(eo, "gravity"), e.gravity);
            e.wind = SerialToVec3(GetField(eo, "wind"), e.wind);
            e.drag = static_cast<f32>(GetField(eo, "drag").AsFloat(0.1));
            e.curlNoiseAmplitude = static_cast<f32>(GetField(eo, "curlNoiseAmplitude").AsFloat(0.0));
            e.curlNoiseFrequency = static_cast<f32>(GetField(eo, "curlNoiseFrequency").AsFloat(1.0));
            e.curlNoiseOctaves = static_cast<u32>(GetField(eo, "curlNoiseOctaves").AsInt(1));
            e.vectorFieldPath = GetField(eo, "vectorFieldPath").AsString("");
            e.vectorFieldIntensity = static_cast<f32>(GetField(eo, "vectorFieldIntensity").AsFloat(0.0));
            e.vectorFieldTightness = static_cast<f32>(GetField(eo, "vectorFieldTightness").AsFloat(0.0));
            e.vortexStrength = static_cast<f32>(GetField(eo, "vortexStrength").AsFloat(0.0));
            e.enablePlaneCollision = GetField(eo, "enablePlaneCollision").AsBool(false);
            e.collisionPlaneY = static_cast<f32>(GetField(eo, "collisionPlaneY").AsFloat(0.0));
            e.collisionRestitution = static_cast<f32>(GetField(eo, "collisionRestitution").AsFloat(0.4));
            e.killOnCollision = GetField(eo, "killOnCollision").AsBool(false);
            e.renderer = static_cast<RendererKind>(GetField(eo, "renderer").AsInt(0));
            e.materialPath = GetField(eo, "materialPath").AsString("");
            e.meshPath = GetField(eo, "meshPath").AsString("");
            e.overflowPolicy = static_cast<OverflowPolicy>(GetField(eo, "overflowPolicy").AsInt(0));
            e.shapeInnerRadius = static_cast<f32>(GetField(eo, "shapeInnerRadius").AsFloat(0.0));
            e.radialForceStrength = static_cast<f32>(GetField(eo, "radialForceStrength").AsFloat(0.0));
            e.collisionFriction = static_cast<f32>(GetField(eo, "collisionFriction").AsFloat(0.2));
            e.flipbookCols = static_cast<u32>(GetField(eo, "flipbookCols").AsInt(1));
            e.flipbookRows = static_cast<u32>(GetField(eo, "flipbookRows").AsInt(1));
            e.flipbookFps = static_cast<f32>(GetField(eo, "flipbookFps").AsFloat(12.0));
            e.rotation3DMinDeg = SerialToVec3(GetField(eo, "rotation3DMinDeg"), e.rotation3DMinDeg);
            e.rotation3DMaxDeg = SerialToVec3(GetField(eo, "rotation3DMaxDeg"), e.rotation3DMaxDeg);
            e.angularVelocityMinDeg = SerialToVec3(GetField(eo, "angularVelocityMinDeg"), e.angularVelocityMinDeg);
            e.angularVelocityMaxDeg = SerialToVec3(GetField(eo, "angularVelocityMaxDeg"), e.angularVelocityMaxDeg);
            e.meshCastShadows = GetField(eo, "meshCastShadows").AsBool(e.meshCastShadows);
            e.meshReceiveLighting = GetField(eo, "meshReceiveLighting").AsBool(e.meshReceiveLighting);
            e.volumetricDensityMultiplier = static_cast<f32>(
                GetField(eo, "volumetricDensityMultiplier").AsFloat(e.volumetricDensityMultiplier));
            e.volumetricRadiusMultiplier = static_cast<f32>(
                GetField(eo, "volumetricRadiusMultiplier").AsFloat(e.volumetricRadiusMultiplier));
            e.volumetricDensityFalloff = static_cast<DensityFalloff>(
                GetField(eo, "volumetricDensityFalloff").AsInt(static_cast<i64>(e.volumetricDensityFalloff)));
            e.volumetricResolution = static_cast<u32>(
                GetField(eo, "volumetricResolution").AsInt(e.volumetricResolution));
            e.volumetricRayMarchSteps = static_cast<u32>(
                GetField(eo, "volumetricRayMarchSteps").AsInt(e.volumetricRayMarchSteps));
            e.volumetricMaxRayDistance = static_cast<f32>(
                GetField(eo, "volumetricMaxRayDistance").AsFloat(e.volumetricMaxRayDistance));
            e.volumetricScatteringStrength = static_cast<f32>(
                GetField(eo, "volumetricScatteringStrength").AsFloat(e.volumetricScatteringStrength));
            e.volumetricAbsorptionStrength = static_cast<f32>(
                GetField(eo, "volumetricAbsorptionStrength").AsFloat(e.volumetricAbsorptionStrength));
            e.volumetricEmissionMultiplier = static_cast<f32>(
                GetField(eo, "volumetricEmissionMultiplier").AsFloat(e.volumetricEmissionMultiplier));
            e.volumetricAnisotropy = static_cast<f32>(
                GetField(eo, "volumetricAnisotropy").AsFloat(e.volumetricAnisotropy));
            e.volumetricShadowQuality = static_cast<ShadowQuality>(
                GetField(eo, "volumetricShadowQuality").AsInt(static_cast<i64>(e.volumetricShadowQuality)));
            e.volumetricNoiseStrength = static_cast<f32>(
                GetField(eo, "volumetricNoiseStrength").AsFloat(e.volumetricNoiseStrength));
            e.volumetricNoiseFrequency = static_cast<f32>(
                GetField(eo, "volumetricNoiseFrequency").AsFloat(e.volumetricNoiseFrequency));
            e.volumetricTemporalAccumulation =
                GetField(eo, "volumetricTemporalAccumulation").AsBool(e.volumetricTemporalAccumulation);
            e.volumetricRenderingQuality = static_cast<QualityLevel>(
                GetField(eo, "volumetricRenderingQuality").AsInt(static_cast<i64>(e.volumetricRenderingQuality)));
            e.volumetricDistanceLod = GetField(eo, "volumetricDistanceLod").AsBool(e.volumetricDistanceLod);
            e.volumetricLodDistance = static_cast<f32>(
                GetField(eo, "volumetricLodDistance").AsFloat(e.volumetricLodDistance));
            e.volumetricAnisotropicScale =
                SerialToVec3(GetField(eo, "volumetricAnisotropicScale"), e.volumetricAnisotropicScale);
            e.volumetricTemperatureScale = static_cast<f32>(
                GetField(eo, "volumetricTemperatureScale").AsFloat(e.volumetricTemperatureScale));
            const auto& bursts = GetField(eo, "bursts");
            if (bursts.IsArray()) {
                for (const auto& bo : bursts.Elements()) {
                    if (!bo.IsObject()) continue;
                    e.bursts.push_back({static_cast<f32>(GetField(bo, "time").AsFloat(0.0)),
                                        static_cast<u32>(GetField(bo, "count").AsInt(10)),
                                        static_cast<u32>(GetField(bo, "repeatCount").AsInt(1)),
                                        static_cast<f32>(GetField(bo, "repeatInterval").AsFloat(1.0))});
                }
            }
            const auto& mods = GetField(eo, "modules");
            if (mods.IsArray()) {
                for (const auto& mo : mods.Elements()) {
                    if (!mo.IsObject()) continue;
                    LumeXModuleBinding m;
                    m.type = GetField(mo, "type").AsString("");
                    m.enabled = GetField(mo, "enabled").AsBool(true);
                    const auto& vals = GetField(mo, "values");
                    if (vals.IsObject()) {
                        for (const auto& [key, value] : vals.Members()) {
                            m.values[key] = static_cast<f32>(value.AsFloat(0.0));
                        }
                    }
                    e.modules.push_back(std::move(m));
                }
            }
            e.generateDeathEvents = GetField(eo, "generateDeathEvents").AsBool(false);
            e.generateCollisionEvents = GetField(eo, "generateCollisionEvents").AsBool(false);
            e.generateSpawnEvents = GetField(eo, "generateSpawnEvents").AsBool(false);
            const auto& handlers = GetField(eo, "eventHandlers");
            if (handlers.IsArray()) {
                for (const auto& ho : handlers.Elements()) {
                    if (!ho.IsObject()) continue;
                    LumeXEventHandlerBinding h;
                    h.eventType = static_cast<LumeXEventType>(
                        GetField(ho, "eventType").AsInt(static_cast<i64>(LumeXEventType::ParticleDeath)));
                    h.sourceEmitterId = GetField(ho, "sourceEmitterId").AsString("");
                    h.spawnCountMin = static_cast<u32>(GetField(ho, "spawnCountMin").AsInt(1));
                    h.spawnCountMax = static_cast<u32>(GetField(ho, "spawnCountMax").AsInt(1));
                    h.inheritVelocity = static_cast<f32>(GetField(ho, "inheritVelocity").AsFloat(0.0));
                    h.inheritPositionJitter = static_cast<f32>(GetField(ho, "inheritPositionJitter").AsFloat(0.0));
                    h.maxEventsPerFrame = static_cast<u32>(GetField(ho, "maxEventsPerFrame").AsInt(256));
                    h.enabled = GetField(ho, "enabled").AsBool(true);
                    e.eventHandlers.push_back(h);
                }
            }
            e.sizeCurve = SerialToCurve(GetField(eo, "sizeCurve"));
            e.alphaCurve = SerialToCurve(GetField(eo, "alphaCurve"));
            e.colorGradient = SerialToGradient(GetField(eo, "colorGradient"));
            e.densityCurve = SerialToCurve(GetField(eo, "densityCurve"));
            e.emissionCurve = SerialToCurve(GetField(eo, "emissionCurve"));
            e.temperatureCurve = SerialToCurve(GetField(eo, "temperatureCurve"));
            out.emitters.push_back(std::move(e));
        }
    }
    const auto& params = GetField(root, "userParameters");
    if (params.IsObject()) {
        for (const auto& [key, value] : params.Members()) {
            out.userParameters[key] = SerialToParameter(value);
        }
    }
    return true;
}

Math::Vec3 LumeXVectorFieldAsset::Sample(const Math::Vec3& localPos) const {
    if (!IsValid()) return {0.0f, 0.0f, 0.0f};

    // Map local position [-half, +half] -> continuous grid coords [0, dim-1].
    auto axis = [](f32 p, f32 half, u32 dim) -> f32 {
        if (dim <= 1 || half <= 0.0f) return 0.0f;
        const f32 n = (p + half) / (2.0f * half);  // 0..1
        const f32 g = n * static_cast<f32>(dim - 1);
        return std::clamp(g, 0.0f, static_cast<f32>(dim - 1));
    };
    const f32 gx = axis(localPos.x, boundsHalfExtents.x, dimX);
    const f32 gy = axis(localPos.y, boundsHalfExtents.y, dimY);
    const f32 gz = axis(localPos.z, boundsHalfExtents.z, dimZ);

    const u32 x0 = static_cast<u32>(std::floor(gx));
    const u32 y0 = static_cast<u32>(std::floor(gy));
    const u32 z0 = static_cast<u32>(std::floor(gz));
    const u32 x1 = std::min(x0 + 1, dimX - 1);
    const u32 y1 = std::min(y0 + 1, dimY - 1);
    const u32 z1 = std::min(z0 + 1, dimZ - 1);
    const f32 fx = gx - static_cast<f32>(x0);
    const f32 fy = gy - static_cast<f32>(y0);
    const f32 fz = gz - static_cast<f32>(z0);

    auto at = [&](u32 x, u32 y, u32 z) -> const Math::Vec3& {
        return vectors[x + y * dimX + z * static_cast<usize>(dimX) * dimY];
    };
    auto lerp = [](const Math::Vec3& a, const Math::Vec3& b, f32 t) {
        return a + (b - a) * t;
    };

    const Math::Vec3 c00 = lerp(at(x0, y0, z0), at(x1, y0, z0), fx);
    const Math::Vec3 c10 = lerp(at(x0, y1, z0), at(x1, y1, z0), fx);
    const Math::Vec3 c01 = lerp(at(x0, y0, z1), at(x1, y0, z1), fx);
    const Math::Vec3 c11 = lerp(at(x0, y1, z1), at(x1, y1, z1), fx);
    const Math::Vec3 c0 = lerp(c00, c10, fy);
    const Math::Vec3 c1 = lerp(c01, c11, fy);
    return lerp(c0, c1, fz);
}

SerialValue LumeXVectorFieldAsset::Serialize() const {
    SerialValue root = SerialValue::MakeObject();
    root["version"] = static_cast<i64>(version);
    root["name"] = name;
    root["dimX"] = static_cast<i64>(dimX);
    root["dimY"] = static_cast<i64>(dimY);
    root["dimZ"] = static_cast<i64>(dimZ);
    root["boundsHalfExtents"] = Vec3ToSerial(boundsHalfExtents);
    SerialValue vecs = SerialValue::MakeArray();
    for (const auto& v : vectors) {
        vecs.PushBack(static_cast<f64>(v.x));
        vecs.PushBack(static_cast<f64>(v.y));
        vecs.PushBack(static_cast<f64>(v.z));
    }
    root["vectors"] = std::move(vecs);
    return root;
}

bool LumeXVectorFieldAsset::Deserialize(const SerialValue& root, LumeXVectorFieldAsset& out) {
    if (!root.IsObject()) return false;
    out = LumeXVectorFieldAsset{};
    out.version = static_cast<u32>(GetField(root, "version").AsInt(1));
    out.name = GetField(root, "name").AsString("VectorField");
    out.dimX = static_cast<u32>(GetField(root, "dimX").AsInt(8));
    out.dimY = static_cast<u32>(GetField(root, "dimY").AsInt(8));
    out.dimZ = static_cast<u32>(GetField(root, "dimZ").AsInt(8));
    out.boundsHalfExtents = SerialToVec3(GetField(root, "boundsHalfExtents"), out.boundsHalfExtents);
    out.vectors.clear();
    const auto& vecs = GetField(root, "vectors");
    if (vecs.IsArray()) {
        const auto& els = vecs.Elements();
        out.vectors.reserve(els.size() / 3);
        for (usize i = 0; i + 2 < els.size(); i += 3) {
            out.vectors.push_back({static_cast<f32>(els[i].AsFloat(0.0)),
                                   static_cast<f32>(els[i + 1].AsFloat(0.0)),
                                   static_cast<f32>(els[i + 2].AsFloat(0.0))});
        }
    }
    return true;
}

LumeXVectorFieldAsset LumeXVectorFieldAsset::GenerateCurlNoise(u32 dim, const Math::Vec3& halfExtents,
                                                              f32 frequency, u32 octaves, u32 seed) {
    LumeXVectorFieldAsset field;
    field.name = "CurlNoiseField";
    dim = std::max(2u, dim);
    field.dimX = field.dimY = field.dimZ = dim;
    field.boundsHalfExtents = halfExtents;
    field.vectors.resize(static_cast<usize>(dim) * dim * dim);
    // A fixed offset decorrelates fields baked with different seeds.
    const f32 so = static_cast<f32>(seed % 997u) * 1.37f;
    for (u32 z = 0; z < dim; ++z)
        for (u32 y = 0; y < dim; ++y)
            for (u32 x = 0; x < dim; ++x) {
                // Cell-center position in local space.
                auto coord = [&](u32 i, f32 half, u32 d) {
                    const f32 n = (static_cast<f32>(i) + 0.5f) / static_cast<f32>(d);  // 0..1
                    return (n * 2.0f - 1.0f) * half;
                };
                const Math::Vec3 p{coord(x, halfExtents.x, dim) + so,
                                   coord(y, halfExtents.y, dim) + so,
                                   coord(z, halfExtents.z, dim) + so};
                field.vectors[x + y * dim + z * static_cast<usize>(dim) * dim] =
                    Math::CurlNoiseFbm3(p * frequency, octaves);
            }
    return field;
}

LumeXVectorFieldAsset ResolveLumeXVectorField(const std::string& path) {
    if (path.empty()) return {};

    // Procedural curl-noise spec: "curl[:freq[:octaves[:dim[:halfExtent]]]]".
    if (path.rfind("curl", 0) == 0) {
        f32 freq = 0.3f;
        u32 octaves = 2;
        u32 dim = 16;
        f32 half = 10.0f;
        // Parse ':'-separated numeric params after the "curl" prefix.
        std::vector<std::string> toks;
        {
            std::stringstream ss(path);
            std::string t;
            while (std::getline(ss, t, ':')) toks.push_back(t);
        }
        auto parseF = [](const std::string& s, f32 def) {
            try { return std::stof(s); } catch (...) { return def; }
        };
        auto parseU = [](const std::string& s, u32 def) {
            try { return static_cast<u32>(std::stoul(s)); } catch (...) { return def; }
        };
        if (toks.size() > 1) freq = parseF(toks[1], freq);
        if (toks.size() > 2) octaves = std::max(1u, parseU(toks[2], octaves));
        if (toks.size() > 3) dim = std::clamp(parseU(toks[3], dim), 2u, 64u);
        if (toks.size() > 4) half = parseF(toks[4], half);

        // Deterministic seed from the full spec string.
        u32 seed = 2166136261u;
        for (char c : path) {
            seed ^= static_cast<u32>(static_cast<unsigned char>(c));
            seed *= 16777619u;
        }
        return LumeXVectorFieldAsset::GenerateCurlNoise(dim, {half, half, half}, freq, octaves, seed);
    }

    // Otherwise, load a JSON vector-field file if it exists on disk.
    std::error_code ec;
    if (std::filesystem::exists(path, ec) && std::filesystem::is_regular_file(path, ec)) {
        std::ifstream in(path, std::ios::binary);
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            std::string err;
            if (auto parsed = ParseJson(ss.str(), &err)) {
                LumeXVectorFieldAsset field;
                if (LumeXVectorFieldAsset::Deserialize(*parsed, field) && field.IsValid()) {
                    return field;
                }
            }
        }
    }
    return {};
}

void ResolveLumeXVectorFields(const LumeXSystemAsset& asset,
                              std::unordered_map<std::string, LumeXVectorFieldAsset>& out) {
    for (const auto& em : asset.emitters) {
        if (em.vectorFieldPath.empty() || em.vectorFieldIntensity == 0.0f) continue;
        if (out.find(em.vectorFieldPath) != out.end()) continue;  // dedup
        LumeXVectorFieldAsset field = ResolveLumeXVectorField(em.vectorFieldPath);
        if (field.IsValid()) out.emplace(em.vectorFieldPath, std::move(field));
    }
}

LumeXSystemAsset LumeXSystemAsset::MakeTemplate(std::string_view templateName) {
    LumeXSystemAsset sys;
    sys.name = std::string(templateName);

    // Multi-emitter, event-driven explosion: a fast fiery "Core" burst whose
    // particle deaths spawn "Smoke" and "Sparks" sub-emitters, plus a one-shot
    // "Flash" light. Demonstrates the LumeX event system (generators/handlers).
    if (templateName == "FX_ExplosionComposite") {
        LumeXEmitterAsset core;
        core.id = "Core";
        core.name = "Core";
        core.looping = false;
        core.duration = 2.0f;
        core.spawnRate = 0.0f;
        core.maxParticles = 512;
        core.bursts.push_back({0.0f, 110, 1, 1.0f});
        core.shape = EmitterShape::Sphere;
        core.shapeRadius = 0.25f;
        core.lifetimeMin = 0.35f;
        core.lifetimeMax = 0.6f;
        core.velocityMin = {-9.0f, 0.0f, -9.0f};
        core.velocityMax = {9.0f, 11.0f, 9.0f};
        core.drag = 2.0f;
        core.colorStart = {1.0f, 0.85f, 0.35f, 1.0f};
        core.colorEnd = {0.9f, 0.2f, 0.03f, 0.0f};
        core.spriteSizeMin = {0.3f, 0.3f};
        core.spriteSizeMax = {0.55f, 0.55f};
        core.generateDeathEvents = true;

        LumeXEmitterAsset flash;
        flash.id = "Flash";
        flash.name = "Flash";
        flash.looping = false;
        flash.duration = 1.0f;
        flash.spawnRate = 0.0f;
        flash.maxParticles = 4;
        flash.bursts.push_back({0.0f, 1, 1, 1.0f});
        flash.shape = EmitterShape::Point;
        flash.lifetimeMin = 0.2f;
        flash.lifetimeMax = 0.25f;
        flash.velocityMin = {0.0f, 0.0f, 0.0f};
        flash.velocityMax = {0.0f, 0.0f, 0.0f};
        flash.gravity = {0.0f, 0.0f, 0.0f};
        flash.renderer = RendererKind::Light;
        flash.colorStart = {1.0f, 0.7f, 0.3f, 1.0f};
        flash.colorEnd = {1.0f, 0.4f, 0.1f, 0.0f};
        flash.spriteSizeMin = {6.0f, 6.0f};
        flash.spriteSizeMax = {6.0f, 6.0f};

        LumeXEmitterAsset smoke;
        smoke.id = "Smoke";
        smoke.name = "Smoke";
        smoke.looping = false;
        smoke.duration = 4.0f;
        smoke.spawnRate = 0.0f;  // event-spawned only
        smoke.maxParticles = 1024;
        smoke.shape = EmitterShape::Point;
        smoke.lifetimeMin = 1.2f;
        smoke.lifetimeMax = 2.4f;
        smoke.velocityMin = {-0.4f, 0.6f, -0.4f};
        smoke.velocityMax = {0.4f, 1.4f, 0.4f};
        smoke.gravity = {0.0f, 0.4f, 0.0f};
        smoke.drag = 0.6f;
        smoke.curlNoiseAmplitude = 0.7f;
        smoke.colorStart = {0.3f, 0.3f, 0.3f, 0.5f};
        smoke.colorEnd = {0.12f, 0.12f, 0.12f, 0.0f};
        smoke.spriteSizeMin = {0.5f, 0.5f};
        smoke.spriteSizeMax = {0.9f, 0.9f};
        smoke.sizeCurve = LumeXCurve::Linear(0.6f, 1.8f);
        smoke.eventHandlers.push_back(
            {LumeXEventType::ParticleDeath, "Core", 1, 2, 0.15f, 0.15f, 256, true});

        LumeXEmitterAsset sparks;
        sparks.id = "Sparks";
        sparks.name = "Sparks";
        sparks.looping = false;
        sparks.duration = 3.0f;
        sparks.spawnRate = 0.0f;  // event-spawned only
        sparks.maxParticles = 512;
        sparks.shape = EmitterShape::Point;
        sparks.lifetimeMin = 0.4f;
        sparks.lifetimeMax = 0.9f;
        sparks.velocityMin = {-1.5f, 0.0f, -1.5f};
        sparks.velocityMax = {1.5f, 2.0f, 1.5f};
        sparks.drag = 0.2f;
        sparks.renderer = RendererKind::Ribbon;
        sparks.colorStart = {1.0f, 0.9f, 0.45f, 1.0f};
        sparks.colorEnd = {1.0f, 0.35f, 0.05f, 0.0f};
        sparks.spriteSizeMin = {0.08f, 0.08f};
        sparks.spriteSizeMax = {0.14f, 0.14f};
        sparks.eventHandlers.push_back(
            {LumeXEventType::ParticleDeath, "Core", 0, 1, 0.6f, 0.05f, 256, true});

        sys.emitters.push_back(std::move(core));
        sys.emitters.push_back(std::move(flash));
        sys.emitters.push_back(std::move(smoke));
        sys.emitters.push_back(std::move(sparks));
        return sys;
    }

    LumeXEmitterAsset em;
    em.name = std::string(templateName) + "_Emitter";

    if (templateName == "FX_Fire") {
        em.shape = EmitterShape::Cone;
        em.shapeRadius = 0.4f;
        em.spawnRate = 60.0f;
        em.lifetimeMin = 0.6f;
        em.lifetimeMax = 1.2f;
        em.velocityMin = {-0.3f, 2.0f, -0.3f};
        em.velocityMax = {0.3f, 4.0f, 0.3f};
        em.colorStart = {1.0f, 0.65f, 0.15f, 1.0f};
        em.colorEnd = {0.9f, 0.15f, 0.02f, 0.0f};
        em.gravity = {0.0f, 1.5f, 0.0f};
        em.curlNoiseAmplitude = 1.5f;
    } else if (templateName == "FX_Explosion") {
        em.looping = false;
        em.duration = 2.0f;
        em.spawnRate = 0.0f;
        em.bursts.push_back({0.0f, 120, 1, 1.0f});
        em.shape = EmitterShape::Sphere;
        em.shapeRadius = 0.3f;
        em.velocityMin = {-8.0f, 1.0f, -8.0f};
        em.velocityMax = {8.0f, 10.0f, 8.0f};
        em.colorStart = {1.0f, 0.8f, 0.25f, 1.0f};
        em.colorEnd = {0.2f, 0.2f, 0.2f, 0.0f};
        em.drag = 1.5f;
    } else if (templateName == "FX_Smoke") {
        em.shape = EmitterShape::Disc;
        em.shapeRadius = 0.6f;
        em.spawnRate = 20.0f;
        em.lifetimeMin = 2.5f;
        em.lifetimeMax = 4.0f;
        em.velocityMin = {-0.2f, 0.8f, -0.2f};
        em.velocityMax = {0.2f, 1.6f, 0.2f};
        em.colorStart = {0.45f, 0.45f, 0.45f, 0.6f};
        em.colorEnd = {0.25f, 0.25f, 0.25f, 0.0f};
        em.gravity = {0.0f, 0.3f, 0.0f};
        em.curlNoiseAmplitude = 0.8f;
    } else if (templateName == "FX_Sparks") {
        em.shape = EmitterShape::Point;
        em.spawnRate = 80.0f;
        em.lifetimeMin = 0.5f;
        em.lifetimeMax = 1.2f;
        em.velocityMin = {-3.5f, 2.0f, -3.5f};
        em.velocityMax = {3.5f, 6.0f, 3.5f};
        em.colorStart = {1.0f, 0.85f, 0.3f, 1.0f};
        em.colorEnd = {1.0f, 0.3f, 0.05f, 0.0f};
        em.enablePlaneCollision = true;
        em.collisionRestitution = 0.55f;
    } else if (templateName == "FX_Rain") {
        em.shape = EmitterShape::Box;
        em.shapeExtents = {15.0f, 0.5f, 15.0f};
        em.spawnRate = 400.0f;
        em.lifetimeMin = 1.5f;
        em.lifetimeMax = 2.0f;
        em.velocityMin = {0.0f, -18.0f, 0.0f};
        em.velocityMax = {0.2f, -22.0f, 0.2f};
        em.colorStart = {0.75f, 0.85f, 0.95f, 0.7f};
        em.colorEnd = {0.75f, 0.85f, 0.95f, 0.2f};
        em.enablePlaneCollision = true;
        em.killOnCollision = true;
    } else if (templateName == "FX_Snow") {
        em.shape = EmitterShape::Box;
        em.shapeExtents = {15.0f, 0.5f, 15.0f};
        em.spawnRate = 180.0f;
        em.lifetimeMin = 4.0f;
        em.lifetimeMax = 6.0f;
        em.velocityMin = {-0.5f, -1.5f, -0.5f};
        em.velocityMax = {0.5f, -2.5f, 0.5f};
        em.gravity = {0.0f, -0.2f, 0.0f};
        em.curlNoiseAmplitude = 0.6f;
    } else if (templateName == "FX_MagicOrb") {
        em.shape = EmitterShape::Sphere;
        em.shapeRadius = 1.0f;
        em.surfaceOnly = true;
        em.spawnRate = 90.0f;
        em.vortexStrength = 4.0f;
        em.gravity = {0.0f, 0.0f, 0.0f};
        em.colorStart = {0.3f, 0.7f, 1.0f, 1.0f};
        em.colorEnd = {0.6f, 0.2f, 1.0f, 0.0f};
    } else if (templateName == "FX_SwordTrail") {
        em.renderer = RendererKind::Ribbon;
        em.spawnRate = 120.0f;
        em.lifetimeMin = 0.25f;
        em.lifetimeMax = 0.35f;
        em.gravity = {0.0f, 0.0f, 0.0f};
    } else if (templateName == "FX_Debris") {
        em.renderer = RendererKind::Mesh;
        em.looping = false;
        em.bursts.push_back({0.0f, 32, 1, 1.0f});
        em.enablePlaneCollision = true;
        em.collisionRestitution = 0.35f;
    } else if (templateName == "FX_Lightning") {
        em.renderer = RendererKind::Beam;
        em.spawnRate = 30.0f;
        em.lifetimeMin = 0.1f;
        em.lifetimeMax = 0.2f;
        em.colorStart = {0.5f, 0.85f, 1.0f, 1.0f};
    } else if (templateName == "FX_Fireflies") {
        em.shape = EmitterShape::Box;
        em.shapeExtents = {6.0f, 2.0f, 6.0f};
        em.spawnRate = 15.0f;
        em.lifetimeMin = 3.0f;
        em.lifetimeMax = 5.0f;
        em.gravity = {0.0f, 0.0f, 0.0f};
        em.curlNoiseAmplitude = 1.2f;
        em.colorStart = {0.75f, 1.0f, 0.3f, 1.0f};
    }

    sys.emitters.push_back(std::move(em));
    return sys;
}

}  // namespace Luma::LumeX
