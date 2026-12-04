#include "Luma/Waterscape/Assets/WaterAssets.h"

#include <algorithm>
#include <cmath>

namespace Luma::Waterscape {

namespace {
const SerialValue& Field(const SerialValue& o, std::string_view k) {
    static const SerialValue kNull;
    if (const auto* f = o.Find(k)) return *f;
    return kNull;
}

SerialValue Vec2ToSerial(Math::Vec2 v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(SerialValue(static_cast<f64>(v.x)));
    a.PushBack(SerialValue(static_cast<f64>(v.y)));
    return a;
}

Math::Vec2 Vec2FromSerial(const SerialValue& v, Math::Vec2 def) {
    if (!v.IsArray() || v.Size() < 2) return def;
    return {static_cast<f32>(v.At(0).AsFloat(def.x)), static_cast<f32>(v.At(1).AsFloat(def.y))};
}

SerialValue Vec3ToSerial(Math::Vec3 v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(SerialValue(static_cast<f64>(v.x)));
    a.PushBack(SerialValue(static_cast<f64>(v.y)));
    a.PushBack(SerialValue(static_cast<f64>(v.z)));
    return a;
}

Math::Vec3 Vec3FromSerial(const SerialValue& v, Math::Vec3 def) {
    if (!v.IsArray() || v.Size() < 3) return def;
    return {static_cast<f32>(v.At(0).AsFloat(def.x)),
            static_cast<f32>(v.At(1).AsFloat(def.y)),
            static_cast<f32>(v.At(2).AsFloat(def.z))};
}
}  // namespace

SerialValue WaterBodySettings::ToSerial() const {
    SerialValue o = SerialValue::MakeObject();
    o["waterLevel"] = SerialValue(static_cast<f64>(waterLevel));
    o["waterDepth"] = SerialValue(static_cast<f64>(waterDepth));
    o["density"] = SerialValue(static_cast<f64>(density));
    o["surfaceMaterial"] = SerialValue(surfaceMaterial);
    o["shorelineFoamDistance"] = SerialValue(static_cast<f64>(shorelineFoamDistance));
    o["shorelineBlendDistance"] = SerialValue(static_cast<f64>(shorelineBlendDistance));
    o["shorelineDepthFade"] = SerialValue(static_cast<f64>(shorelineDepthFade));
    return o;
}

bool WaterBodySettings::FromSerial(const SerialValue& v, WaterBodySettings& out) {
    if (!v.IsObject()) return false;
    out.waterLevel = static_cast<f32>(Field(v, "waterLevel").AsFloat(out.waterLevel));
    out.waterDepth = static_cast<f32>(Field(v, "waterDepth").AsFloat(out.waterDepth));
    out.density = static_cast<f32>(Field(v, "density").AsFloat(out.density));
    out.surfaceMaterial = Field(v, "surfaceMaterial").AsString(out.surfaceMaterial);
    out.shorelineFoamDistance = static_cast<f32>(Field(v, "shorelineFoamDistance").AsFloat(out.shorelineFoamDistance));
    out.shorelineBlendDistance = static_cast<f32>(Field(v, "shorelineBlendDistance").AsFloat(out.shorelineBlendDistance));
    out.shorelineDepthFade = static_cast<f32>(Field(v, "shorelineDepthFade").AsFloat(out.shorelineDepthFade));
    return true;
}

CRXSH::Water::GerstnerFieldDesc WaterWaveAsset::ToGerstnerFieldDesc(f32 baseWaterHeight, f32 intensityScale) const {
    CRXSH::Water::GerstnerFieldDesc desc;
    desc.baseWaterHeight = baseWaterHeight;
    desc.gravity = 9.81f;

    f32 amp = std::max(0.0f, waveAmplitude * intensityScale);
    if (amp <= 0.0f) return desc;

    f32 freq = std::max(0.01f, waveFrequency);
    f32 wavelength = 1.0f / freq;

    CRXSH::Water::GerstnerWave primary;
    primary.direction = {waveDirection.x, waveDirection.y};
    primary.amplitude = amp;
    primary.wavelength = wavelength;
    primary.steepness = std::clamp(steepness, 0.0f, 1.0f);
    primary.speed = waveSpeed;
    desc.waves.push_back(primary);

    if (surfaceTurbulence > 0.01f) {
        CRXSH::Water::GerstnerWave secondary;
        secondary.direction = {-waveDirection.y * 0.6f + waveDirection.x * 0.8f,
                               waveDirection.x * 0.6f + waveDirection.y * 0.8f};
        secondary.amplitude = amp * std::clamp(surfaceTurbulence, 0.0f, 0.5f);
        secondary.wavelength = std::max(0.5f, wavelength * 0.45f);
        secondary.steepness = std::clamp(steepness * 0.7f, 0.0f, 1.0f);
        secondary.speed = waveSpeed * 1.15f;
        desc.waves.push_back(secondary);
    }
    return desc;
}

SerialValue WaterWaveAsset::ToSerial() const {
    SerialValue o = SerialValue::MakeObject();
    o["waveAmplitude"] = SerialValue(static_cast<f64>(waveAmplitude));
    o["waveFrequency"] = SerialValue(static_cast<f64>(waveFrequency));
    o["waveDirection"] = Vec2ToSerial(waveDirection);
    o["waveSpeed"] = SerialValue(static_cast<f64>(waveSpeed));
    o["steepness"] = SerialValue(static_cast<f64>(steepness));
    o["surfaceTurbulence"] = SerialValue(static_cast<f64>(surfaceTurbulence));
    return o;
}

bool WaterWaveAsset::FromSerial(const SerialValue& v, WaterWaveAsset& out) {
    if (!v.IsObject()) return false;
    out.waveAmplitude = static_cast<f32>(Field(v, "waveAmplitude").AsFloat(out.waveAmplitude));
    out.waveFrequency = static_cast<f32>(Field(v, "waveFrequency").AsFloat(out.waveFrequency));
    out.waveDirection = Vec2FromSerial(Field(v, "waveDirection"), out.waveDirection);
    out.waveSpeed = static_cast<f32>(Field(v, "waveSpeed").AsFloat(out.waveSpeed));
    out.steepness = static_cast<f32>(Field(v, "steepness").AsFloat(out.steepness));
    out.surfaceTurbulence = static_cast<f32>(Field(v, "surfaceTurbulence").AsFloat(out.surfaceTurbulence));
    return true;
}

SerialValue WaterSurfaceProfile::ToSerial() const {
    SerialValue o = SerialValue::MakeObject();
    o["absorption"] = Vec3ToSerial(absorption);
    o["scattering"] = Vec3ToSerial(scattering);
    o["refractionIndex"] = SerialValue(static_cast<f64>(refractionIndex));
    o["reflectionIntensity"] = SerialValue(static_cast<f64>(reflectionIntensity));
    o["reflectionRoughness"] = SerialValue(static_cast<f64>(reflectionRoughness));
    o["underwaterFogColor"] = Vec3ToSerial(underwaterFogColor);
    o["underwaterFogDensity"] = SerialValue(static_cast<f64>(underwaterFogDensity));
    return o;
}

bool WaterSurfaceProfile::FromSerial(const SerialValue& v, WaterSurfaceProfile& out) {
    if (!v.IsObject()) return false;
    out.absorption = Vec3FromSerial(Field(v, "absorption"), out.absorption);
    out.scattering = Vec3FromSerial(Field(v, "scattering"), out.scattering);
    out.refractionIndex = static_cast<f32>(Field(v, "refractionIndex").AsFloat(out.refractionIndex));
    out.reflectionIntensity = static_cast<f32>(Field(v, "reflectionIntensity").AsFloat(out.reflectionIntensity));
    out.reflectionRoughness = static_cast<f32>(Field(v, "reflectionRoughness").AsFloat(out.reflectionRoughness));
    out.underwaterFogColor = Vec3FromSerial(Field(v, "underwaterFogColor"), out.underwaterFogColor);
    out.underwaterFogDensity = static_cast<f32>(Field(v, "underwaterFogDensity").AsFloat(out.underwaterFogDensity));
    return true;
}

SerialValue WaterFlowProfile::ToSerial() const {
    SerialValue o = SerialValue::MakeObject();
    o["flowDirection"] = Vec2ToSerial(flowDirection);
    o["flowSpeed"] = SerialValue(static_cast<f64>(flowSpeed));
    o["turbulenceScale"] = SerialValue(static_cast<f64>(turbulenceScale));
    return o;
}

bool WaterFlowProfile::FromSerial(const SerialValue& v, WaterFlowProfile& out) {
    if (!v.IsObject()) return false;
    out.flowDirection = Vec2FromSerial(Field(v, "flowDirection"), out.flowDirection);
    out.flowSpeed = static_cast<f32>(Field(v, "flowSpeed").AsFloat(out.flowSpeed));
    out.turbulenceScale = static_cast<f32>(Field(v, "turbulenceScale").AsFloat(out.turbulenceScale));
    return true;
}

SerialValue BuoyancySettings::ToSerial() const {
    SerialValue o = SerialValue::MakeObject();
    o["useObjectMass"] = SerialValue(useObjectMass);
    o["fluidDensity"] = SerialValue(static_cast<f64>(fluidDensity));
    o["buoyancyMultiplier"] = SerialValue(static_cast<f64>(buoyancyMultiplier));
    o["linearWaterDrag"] = SerialValue(static_cast<f64>(linearWaterDrag));
    o["angularWaterDrag"] = SerialValue(static_cast<f64>(angularWaterDrag));
    o["maxBuoyancyForce"] = SerialValue(static_cast<f64>(maxBuoyancyForce));
    o["waveFollowing"] = SerialValue(waveFollowing);
    o["currentInfluence"] = SerialValue(static_cast<f64>(currentInfluence));
    o["submersionThreshold"] = SerialValue(static_cast<f64>(submersionThreshold));
    return o;
}

bool BuoyancySettings::FromSerial(const SerialValue& v, BuoyancySettings& out) {
    if (!v.IsObject()) return false;
    out.useObjectMass = Field(v, "useObjectMass").AsBool(out.useObjectMass);
    out.fluidDensity = static_cast<f32>(Field(v, "fluidDensity").AsFloat(out.fluidDensity));
    out.buoyancyMultiplier = static_cast<f32>(Field(v, "buoyancyMultiplier").AsFloat(out.buoyancyMultiplier));
    out.linearWaterDrag = static_cast<f32>(Field(v, "linearWaterDrag").AsFloat(out.linearWaterDrag));
    out.angularWaterDrag = static_cast<f32>(Field(v, "angularWaterDrag").AsFloat(out.angularWaterDrag));
    out.maxBuoyancyForce = static_cast<f32>(Field(v, "maxBuoyancyForce").AsFloat(out.maxBuoyancyForce));
    out.waveFollowing = Field(v, "waveFollowing").AsBool(out.waveFollowing);
    out.currentInfluence = static_cast<f32>(Field(v, "currentInfluence").AsFloat(out.currentInfluence));
    out.submersionThreshold = static_cast<f32>(Field(v, "submersionThreshold").AsFloat(out.submersionThreshold));
    return true;
}

}  // namespace Luma::Waterscape
