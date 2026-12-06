#include "Luma/LumeX/Components/LumeXReflection.h"

#include "Luma/LumeX/Assets/LumeXParameterBindings.h"
#include "Luma/Scene/ComponentReflection.h"

namespace Luma {

SerialValue SerialTraits<LumeX::LumeXParameterOverrides>::Write(const LumeX::LumeXParameterOverrides& v) {
    SerialValue obj = SerialValue::MakeObject();
    for (const auto& [name, value] : v.values) obj[name] = LumeX::LumeXParameterValueToSerial(value);
    return obj;
}

void SerialTraits<LumeX::LumeXParameterOverrides>::Read(const SerialValue& s,
                                                        LumeX::LumeXParameterOverrides& v) {
    if (!s.IsObject()) return;
    v.values.clear();
    for (const auto& [name, value] : s.Members())
        if (value.IsObject()) v.values[name] = LumeX::LumeXParameterValueFromSerial(value);
}

template <>
const TypeInfo<LumeX::LumeXComponent>& GetTypeInfo<LumeX::LumeXComponent>() {
    static const TypeInfo<LumeX::LumeXComponent> info = [] {
        TypeBuilder<LumeX::LumeXComponent> b("LumeX");
        b.Property("systemAsset", &LumeX::LumeXComponent::systemAsset).Category("System");
        b.Property("templatePreset", &LumeX::LumeXComponent::templatePreset).Category("System");
        b.Property("enabled", &LumeX::LumeXComponent::enabled).Category("System");
        b.Property("simulationTarget", &LumeX::LumeXComponent::simulationTarget)
            .Category("System").Enum({"Auto", "CPU", "GPU"});
        b.Property("autoActivate", &LumeX::LumeXComponent::autoActivate).Category("Activation");
        b.Property("autoDestroy", &LumeX::LumeXComponent::autoDestroy).Category("Activation");
        b.Property("looping", &LumeX::LumeXComponent::looping).Category("Playback");
        b.Property("playbackSpeed", &LumeX::LumeXComponent::playbackSpeed).Category("Playback").Range(0.0, 10.0);
        b.Property("maxParticles", &LumeX::LumeXComponent::maxParticles).Category("Simulation").Range(1.0, 1048576.0);
        b.Property("warmupSeconds", &LumeX::LumeXComponent::warmupSeconds).Category("Simulation").Range(0.0, 30.0);
        b.Property("randomSeed", &LumeX::LumeXComponent::randomSeed).Category("Simulation");
        b.Property("qualityLevel", &LumeX::LumeXComponent::qualityLevel)
            .Category("Scalability").Enum({"Low", "Medium", "High", "Ultra"});
        b.Property("enableDistanceCulling", &LumeX::LumeXComponent::enableDistanceCulling).Category("Scalability");
        b.Property("maxCullDistance", &LumeX::LumeXComponent::maxCullDistance).Category("Scalability").Range(1.0, 2000.0);
        b.Property("enablePooling", &LumeX::LumeXComponent::enablePooling).Category("Pooling");
        b.Property("visible", &LumeX::LumeXComponent::visible).Category("Rendering");
        b.Property("userParameters", &LumeX::LumeXComponent::userParameters).Category("User Parameters");
        b.Property("activeParticles", &LumeX::LumeXComponent::activeParticles).Category("Debugging");
        b.Property("activeEmitters", &LumeX::LumeXComponent::activeEmitters).Category("Debugging");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LumeX::LumeXEmitterComponent>& GetTypeInfo<LumeX::LumeXEmitterComponent>() {
    static const TypeInfo<LumeX::LumeXEmitterComponent> info = [] {
        TypeBuilder<LumeX::LumeXEmitterComponent> b("LumeXEmitter");
        b.Property("enabled", &LumeX::LumeXEmitterComponent::enabled).Category("Emitter");
        b.Property("spawnRate", &LumeX::LumeXEmitterComponent::spawnRate).Category("Emitter").Range(0.0, 100000.0);
        b.Property("maxParticles", &LumeX::LumeXEmitterComponent::maxParticles).Category("Emitter").Range(1.0, 262144.0);
        b.Property("shape", &LumeX::LumeXEmitterComponent::shape)
            .Category("Location")
            .Enum({"Point", "Line", "Circle", "Ring", "Disc", "Box", "Sphere",
                   "Hemisphere", "Cone", "Cylinder", "Capsule", "Torus"});
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LumeX::LumeXForceComponent>& GetTypeInfo<LumeX::LumeXForceComponent>() {
    static const TypeInfo<LumeX::LumeXForceComponent> info = [] {
        TypeBuilder<LumeX::LumeXForceComponent> b("LumeXForce");
        b.Property("enabled", &LumeX::LumeXForceComponent::enabled).Category("Force");
        b.Property("strength", &LumeX::LumeXForceComponent::strength).Category("Force");
        b.Property("radius", &LumeX::LumeXForceComponent::radius).Category("Force").Range(0.1, 500.0);
        b.Property("direction", &LumeX::LumeXForceComponent::direction).Category("Force");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LumeX::LumeXKillVolumeComponent>& GetTypeInfo<LumeX::LumeXKillVolumeComponent>() {
    static const TypeInfo<LumeX::LumeXKillVolumeComponent> info = [] {
        TypeBuilder<LumeX::LumeXKillVolumeComponent> b("LumeXKillVolume");
        b.Property("active", &LumeX::LumeXKillVolumeComponent::active).Category("Kill Volume");
        b.Property("halfExtents", &LumeX::LumeXKillVolumeComponent::halfExtents).Category("Kill Volume");
        b.Property("invert", &LumeX::LumeXKillVolumeComponent::invert).Category("Kill Volume");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LumeX::LumeXCollisionComponent>& GetTypeInfo<LumeX::LumeXCollisionComponent>() {
    static const TypeInfo<LumeX::LumeXCollisionComponent> info = [] {
        TypeBuilder<LumeX::LumeXCollisionComponent> b("LumeXCollision");
        b.Property("enabled", &LumeX::LumeXCollisionComponent::enabled).Category("Collision");
        b.Property("restitution", &LumeX::LumeXCollisionComponent::restitution).Category("Collision").Range(0.0, 1.0);
        b.Property("friction", &LumeX::LumeXCollisionComponent::friction).Category("Collision").Range(0.0, 1.0);
        b.Property("killOnCollision", &LumeX::LumeXCollisionComponent::killOnCollision).Category("Collision");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LumeX::LumeXTrailComponent>& GetTypeInfo<LumeX::LumeXTrailComponent>() {
    static const TypeInfo<LumeX::LumeXTrailComponent> info = [] {
        TypeBuilder<LumeX::LumeXTrailComponent> b("LumeXTrail");
        b.Property("enabled", &LumeX::LumeXTrailComponent::enabled).Category("Trail");
        b.Property("width", &LumeX::LumeXTrailComponent::width).Category("Trail").Range(0.01, 50.0);
        b.Property("lifetime", &LumeX::LumeXTrailComponent::lifetime).Category("Trail").Range(0.01, 30.0);
        b.Property("minSegmentLength", &LumeX::LumeXTrailComponent::minSegmentLength).Category("Trail").Range(0.01, 10.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LumeX::LumeXBeamComponent>& GetTypeInfo<LumeX::LumeXBeamComponent>() {
    static const TypeInfo<LumeX::LumeXBeamComponent> info = [] {
        TypeBuilder<LumeX::LumeXBeamComponent> b("LumeXBeam");
        b.Property("enabled", &LumeX::LumeXBeamComponent::enabled).Category("Beam");
        b.Property("targetOffset", &LumeX::LumeXBeamComponent::targetOffset).Category("Beam");
        b.Property("width", &LumeX::LumeXBeamComponent::width).Category("Beam").Range(0.01, 20.0);
        b.Property("noiseAmplitude", &LumeX::LumeXBeamComponent::noiseAmplitude).Category("Beam").Range(0.0, 10.0);
        b.Property("segments", &LumeX::LumeXBeamComponent::segments).Category("Beam").Range(2.0, 128.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<LumeX::LumeXWeatherComponent>& GetTypeInfo<LumeX::LumeXWeatherComponent>() {
    static const TypeInfo<LumeX::LumeXWeatherComponent> info = [] {
        TypeBuilder<LumeX::LumeXWeatherComponent> b("LumeXWeather");
        b.Property("enabled", &LumeX::LumeXWeatherComponent::enabled).Category("Weather");
        b.Property("preset", &LumeX::LumeXWeatherComponent::preset).Category("Weather");
        b.Property("halfExtents", &LumeX::LumeXWeatherComponent::halfExtents).Category("Weather");
        b.Property("intensity", &LumeX::LumeXWeatherComponent::intensity).Category("Weather").Range(0.0, 10.0);
        return b.Build();
    }();
    return info;
}

}  // namespace Luma
