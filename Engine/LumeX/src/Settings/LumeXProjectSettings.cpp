#include "Luma/LumeX/Settings/LumeXProjectSettings.h"

#include <algorithm>

namespace Luma::LumeX {

LumeXProjectSettings& LumeXProjectSettings::Global() {
    static LumeXProjectSettings s;
    return s;
}

void LumeXProjectSettings::Sanitize() {
    defaultSimulationFrequencyHz = std::clamp(defaultSimulationFrequencyHz, 15.0f, 240.0f);
    maxSubsteps = std::clamp(maxSubsteps, 1u, 16u);
    maxCatchUpMs = std::clamp(maxCatchUpMs, 10.0f, 500.0f);
    maxCpuParticles = std::clamp(maxCpuParticles, 1024u, 2000000u);
    maxGpuParticles = std::clamp(maxGpuParticles, 4096u, 8000000u);
    maxActiveSystems = std::clamp(maxActiveSystems, 16u, 8192u);
    maxEmittersPerSystem = std::clamp(maxEmittersPerSystem, 1u, 256u);
    maxParticlesPerEmitter = std::clamp(maxParticlesPerEmitter, 64u, 1048576u);
    gpuParticleMemoryBudgetMB = std::clamp(gpuParticleMemoryBudgetMB, 16u, 4096u);
    cpuParticleMemoryBudgetMB = std::clamp(cpuParticleMemoryBudgetMB, 16u, 2048u);
    maxParticleLights = std::clamp(maxParticleLights, 0u, 256u);
    maxEventsPerFrame = std::clamp(maxEventsPerFrame, 256u, 262144u);
    maxEventChainDepth = std::clamp(maxEventChainDepth, 1u, 16u);
    gpuFrameBudgetMs = std::clamp(gpuFrameBudgetMs, 0.5f, 33.3f);
    spawnRateScale = std::clamp(spawnRateScale, 0.1f, 2.0f);
    volumetricMemoryBudgetMB = std::clamp(volumetricMemoryBudgetMB, 8u, 512u);
    volumetricGpuBudgetMs = std::clamp(volumetricGpuBudgetMs, 0.25f, 16.0f);
    volumetricMaxResolution = std::clamp(volumetricMaxResolution, 16u, 160u);
    volumetricResolutionScale = std::clamp(volumetricResolutionScale, 0.25f, 1.0f);
    volumetricLodDistance = std::clamp(volumetricLodDistance, 5.0f, 500.0f);
}

namespace {
const SerialValue& GetField(const SerialValue& obj, std::string_view key) {
    static const SerialValue kNull;
    if (const auto* v = obj.Find(key)) return *v;
    return kNull;
}
}  // namespace

SerialValue LumeXProjectSettings::Serialize() const {
    SerialValue r = SerialValue::MakeObject();
    r["enableLumeX"] = enableLumeX;
    r["defaultSimulationTarget"] = static_cast<i64>(defaultSimulationTarget);
    r["enableComponentPooling"] = enableComponentPooling;
    r["allowCpuFallback"] = allowCpuFallback;
    r["defaultSimulationFrequencyHz"] = static_cast<f64>(defaultSimulationFrequencyHz);
    r["maxSubsteps"] = static_cast<i64>(maxSubsteps);
    r["maxCpuParticles"] = static_cast<i64>(maxCpuParticles);
    r["maxGpuParticles"] = static_cast<i64>(maxGpuParticles);
    r["gpuParticleMemoryBudgetMB"] = static_cast<i64>(gpuParticleMemoryBudgetMB);
    r["maxParticleLights"] = static_cast<i64>(maxParticleLights);
    r["enableVolumetricEffects"] = enableVolumetricEffects;
    r["volumetricMemoryBudgetMB"] = static_cast<i64>(volumetricMemoryBudgetMB);
    r["volumetricGpuBudgetMs"] = static_cast<f64>(volumetricGpuBudgetMs);
    r["volumetricMaxResolution"] = static_cast<i64>(volumetricMaxResolution);
    r["volumetricResolutionScale"] = static_cast<f64>(volumetricResolutionScale);
    r["enableVolumetricTemporal"] = enableVolumetricTemporal;
    r["volumetricLodDistance"] = static_cast<f64>(volumetricLodDistance);
    r["scalabilityTier"] = static_cast<i64>(scalabilityTier);
    r["spawnRateScale"] = static_cast<f64>(spawnRateScale);
    return r;
}

LumeXProjectSettings LumeXProjectSettings::Deserialize(const SerialValue& r) {
    LumeXProjectSettings s;
    if (!r.IsObject()) return s;
    s.enableLumeX = GetField(r, "enableLumeX").AsBool(s.enableLumeX);
    s.defaultSimulationTarget = static_cast<SimulationTarget>(
        GetField(r, "defaultSimulationTarget").AsInt(static_cast<i64>(s.defaultSimulationTarget)));
    s.enableComponentPooling = GetField(r, "enableComponentPooling").AsBool(s.enableComponentPooling);
    s.allowCpuFallback = GetField(r, "allowCpuFallback").AsBool(s.allowCpuFallback);
    s.defaultSimulationFrequencyHz = static_cast<f32>(
        GetField(r, "defaultSimulationFrequencyHz").AsFloat(s.defaultSimulationFrequencyHz));
    s.maxSubsteps = static_cast<u32>(GetField(r, "maxSubsteps").AsInt(s.maxSubsteps));
    s.maxCpuParticles = static_cast<u32>(GetField(r, "maxCpuParticles").AsInt(s.maxCpuParticles));
    s.maxGpuParticles = static_cast<u32>(GetField(r, "maxGpuParticles").AsInt(s.maxGpuParticles));
    s.gpuParticleMemoryBudgetMB = static_cast<u32>(
        GetField(r, "gpuParticleMemoryBudgetMB").AsInt(s.gpuParticleMemoryBudgetMB));
    s.maxParticleLights = static_cast<u32>(GetField(r, "maxParticleLights").AsInt(s.maxParticleLights));
    s.enableVolumetricEffects = GetField(r, "enableVolumetricEffects").AsBool(s.enableVolumetricEffects);
    s.volumetricMemoryBudgetMB = static_cast<u32>(
        GetField(r, "volumetricMemoryBudgetMB").AsInt(s.volumetricMemoryBudgetMB));
    s.volumetricGpuBudgetMs = static_cast<f32>(
        GetField(r, "volumetricGpuBudgetMs").AsFloat(s.volumetricGpuBudgetMs));
    s.volumetricMaxResolution = static_cast<u32>(
        GetField(r, "volumetricMaxResolution").AsInt(s.volumetricMaxResolution));
    s.volumetricResolutionScale = static_cast<f32>(
        GetField(r, "volumetricResolutionScale").AsFloat(s.volumetricResolutionScale));
    s.enableVolumetricTemporal = GetField(r, "enableVolumetricTemporal").AsBool(s.enableVolumetricTemporal);
    s.volumetricLodDistance = static_cast<f32>(
        GetField(r, "volumetricLodDistance").AsFloat(s.volumetricLodDistance));
    s.scalabilityTier = static_cast<QualityLevel>(
        GetField(r, "scalabilityTier").AsInt(static_cast<i64>(s.scalabilityTier)));
    s.spawnRateScale = static_cast<f32>(GetField(r, "spawnRateScale").AsFloat(s.spawnRateScale));
    s.Sanitize();
    return s;
}

}  // namespace Luma::LumeX
