#include "Luma/LumeX/Runtime/LumeXService.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string_view>

#include "Luma/Math/Noise.h"

namespace Luma::LumeX {

namespace {
constexpr f32 kTwoPi = 6.28318530718f;

f32 QualitySpawnScale(QualityLevel q) {
    switch (q) {
        case QualityLevel::Low: return 0.35f;
        case QualityLevel::Medium: return 0.65f;
        case QualityLevel::High: return 1.0f;
        case QualityLevel::Ultra: return 1.25f;
    }
    return 1.0f;
}

// Standard runtime parameters the editor's Parameters panel exposes. Reading
// them here makes the parameters real gameplay inputs instead of stored
// metadata; absent parameters keep their neutral defaults.
f32 ParamFloat(const std::unordered_map<std::string, ParameterValue>& params,
               std::string_view name, f32 fallback) {
    const auto it = params.find(std::string(name));
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<f32>(&it->second)) return *v;
    if (const auto* v = std::get_if<i32>(&it->second)) return static_cast<f32>(*v);
    if (const auto* v = std::get_if<bool>(&it->second)) return *v ? 1.0f : 0.0f;
    return fallback;
}

Math::Vec3 ParamVec3(const std::unordered_map<std::string, ParameterValue>& params,
                     std::string_view name, Math::Vec3 fallback) {
    const auto it = params.find(std::string(name));
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<Math::Vec3>(&it->second)) return *v;
    return fallback;
}

Math::Vec4 ParamVec4(const std::unordered_map<std::string, ParameterValue>& params,
                     std::string_view name, Math::Vec4 fallback) {
    const auto it = params.find(std::string(name));
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<Math::Vec4>(&it->second)) return *v;
    return fallback;
}

Math::Vec3 SampleShapeOffset(const LumeXEmitterAsset& cfg, ParticleCore::ParticleRandom& rng) {
    switch (cfg.shape) {
        case EmitterShape::Point:
            return {0.0f, 0.0f, 0.0f};
        case EmitterShape::Line:
            return {rng.Range(-cfg.shapeExtents.x, cfg.shapeExtents.x), 0.0f, 0.0f};
        case EmitterShape::Circle:
        case EmitterShape::Disc: {
            const f32 ang = rng.Range(0.0f, kTwoPi);
            const f32 r = cfg.surfaceOnly ? cfg.shapeRadius : cfg.shapeRadius * std::sqrt(rng.NextFloat());
            return {std::cos(ang) * r, 0.0f, std::sin(ang) * r};
        }
        case EmitterShape::Ring: {
            const f32 ang = rng.Range(0.0f, kTwoPi);
            const f32 r = rng.Range(cfg.shapeInnerRadius, cfg.shapeRadius);
            return {std::cos(ang) * r, 0.0f, std::sin(ang) * r};
        }
        case EmitterShape::Box:
            return {
                rng.Range(-cfg.shapeExtents.x, cfg.shapeExtents.x),
                rng.Range(-cfg.shapeExtents.y, cfg.shapeExtents.y),
                rng.Range(-cfg.shapeExtents.z, cfg.shapeExtents.z),
            };
        case EmitterShape::Sphere:
            return cfg.surfaceOnly ? (rng.UnitVec3() * cfg.shapeRadius) : (rng.InUnitSphere() * cfg.shapeRadius);
        case EmitterShape::Hemisphere: {
            Math::Vec3 v = cfg.surfaceOnly ? (rng.UnitVec3() * cfg.shapeRadius) : (rng.InUnitSphere() * cfg.shapeRadius);
            v.y = std::abs(v.y);
            return v;
        }
        case EmitterShape::Cone: {
            const f32 h = rng.Range(0.0f, std::max(0.1f, cfg.shapeExtents.y));
            const f32 rMax = cfg.shapeRadius + h * std::tan(cfg.coneAngleDeg * 0.0174532925f);
            const f32 ang = rng.Range(0.0f, kTwoPi);
            const f32 r = cfg.surfaceOnly ? rMax : rMax * std::sqrt(rng.NextFloat());
            return {std::cos(ang) * r, h, std::sin(ang) * r};
        }
        case EmitterShape::Cylinder:
        case EmitterShape::Capsule: {
            const f32 ang = rng.Range(0.0f, kTwoPi);
            const f32 r = cfg.surfaceOnly ? cfg.shapeRadius : cfg.shapeRadius * std::sqrt(rng.NextFloat());
            return {std::cos(ang) * r, rng.Range(-cfg.shapeExtents.y, cfg.shapeExtents.y), std::sin(ang) * r};
        }
        case EmitterShape::Torus: {
            const f32 u = rng.Range(0.0f, kTwoPi);
            const f32 v = rng.Range(0.0f, kTwoPi);
            const f32 major = std::max(0.1f, cfg.shapeRadius);
            const f32 minor = std::max(0.05f, cfg.shapeInnerRadius > 0.0f ? cfg.shapeInnerRadius : 0.25f);
            return {(major + minor * std::cos(v)) * std::cos(u),
                    minor * std::sin(v),
                    (major + minor * std::cos(v)) * std::sin(u)};
        }
    }
    return {0.0f, 0.0f, 0.0f};
}

}  // namespace

LumeXService::SystemInstance* LumeXService::Resolve(InstanceHandle handle) {
    if (handle.index >= m_instances.size()) return nullptr;
    auto& inst = m_instances[handle.index];
    return (inst.alive && inst.generation == handle.generation) ? &inst : nullptr;
}

const LumeXService::SystemInstance* LumeXService::Resolve(InstanceHandle handle) const {
    if (handle.index >= m_instances.size()) return nullptr;
    const auto& inst = m_instances[handle.index];
    return (inst.alive && inst.generation == handle.generation) ? &inst : nullptr;
}

void LumeXService::InitEmitterRuntime(EmitterRuntime& em, const LumeXEmitterAsset& cfg, u32 seed) {
    em.config = cfg;
    em.runtimeEnabled = cfg.enabled;
    em.emissionEnabled = true;
    em.age = 0.0f;
    em.spawnAccumulator = 0.0f;
    em.burstFiredCounts.assign(cfg.bursts.size(), 0u);
    em.rng.Seed(static_cast<u64>(seed == 0 ? 1337u : seed));

    em.layout = ParticleCore::ParticleLayout{};
    em.attrPos = em.layout.AddAttribute("Particles.Position", ParticleCore::AttributeType::Vec3);
    em.attrPrevPos = em.layout.AddAttribute("Particles.PreviousPosition", ParticleCore::AttributeType::Vec3);
    em.attrVel = em.layout.AddAttribute("Particles.Velocity", ParticleCore::AttributeType::Vec3);
    em.attrAge = em.layout.AddAttribute("Particles.Age", ParticleCore::AttributeType::Float);
    em.attrLife = em.layout.AddAttribute("Particles.Lifetime", ParticleCore::AttributeType::Float);
    em.attrColor = em.layout.AddAttribute("Particles.Color", ParticleCore::AttributeType::Vec4);
    em.attrSize = em.layout.AddAttribute("Particles.SpriteSize", ParticleCore::AttributeType::Vec2);
    em.attrBaseSize = em.layout.AddAttribute("Particles.BaseSpriteSize", ParticleCore::AttributeType::Vec2);
    em.attrRot = em.layout.AddAttribute("Particles.Rotation", ParticleCore::AttributeType::Float);
    em.attrRot3D = em.layout.AddAttribute("Particles.Rotation3D", ParticleCore::AttributeType::Vec3);
    em.attrAngVel = em.layout.AddAttribute("Particles.AngularVelocity", ParticleCore::AttributeType::Vec3);
    em.attrDensity = em.layout.AddAttribute("Particles.Density", ParticleCore::AttributeType::Float);
    em.attrEmission = em.layout.AddAttribute("Particles.Emission", ParticleCore::AttributeType::Float);
    em.attrTemperature = em.layout.AddAttribute("Particles.Temperature", ParticleCore::AttributeType::Float);

    em.storage.Initialize(em.layout, std::max(1u, cfg.maxParticles));
}

InstanceHandle LumeXService::CreateInstance(const SpawnDesc& desc) {
    u32 idx = UINT32_MAX;
    if (desc.enablePooling && !m_pool.empty()) {
        idx = m_pool.back();
        m_pool.pop_back();
    } else if (!m_freeSlots.empty()) {
        idx = m_freeSlots.back();
        m_freeSlots.pop_back();
    } else {
        idx = static_cast<u32>(m_instances.size());
        m_instances.emplace_back();
    }

    SystemInstance& inst = m_instances[idx];
    inst.alive = true;
    inst.visible = true;
    inst.autoDestroy = desc.autoDestroy;
    inst.poolingEnabled = desc.enablePooling;
    inst.asset = desc.systemAsset;
    inst.worldPos = desc.worldPosition;
    inst.worldRot = desc.worldRotationEuler;
    inst.worldScale = desc.worldScale;
    inst.playbackRate = std::max(0.0f, desc.playbackRate);
    inst.systemAge = 0.0f;
    inst.tickCount = 0;
    inst.parameters = desc.systemAsset.userParameters;
    inst.events.Clear();
    inst.state = desc.autoActivate ? InstanceState::Running : InstanceState::Inactive;

    inst.vectorFields = desc.resolvedVectorFields;

    const u32 baseSeed = desc.randomSeed != 0 ? desc.randomSeed : desc.systemAsset.randomSeed;
    inst.emitters.resize(desc.systemAsset.emitters.size());
    for (usize i = 0; i < desc.systemAsset.emitters.size(); ++i) {
        InitEmitterRuntime(inst.emitters[i], desc.systemAsset.emitters[i], baseSeed + static_cast<u32>(i) * 977u);
        // Resolve the emitter's vector field (if any) to a stable pointer into
        // this instance's field map.
        const auto& cfg = desc.systemAsset.emitters[i];
        if (!cfg.vectorFieldPath.empty() && cfg.vectorFieldIntensity != 0.0f) {
            auto it = inst.vectorFields.find(cfg.vectorFieldPath);
            if (it != inst.vectorFields.end() && it->second.IsValid()) {
                inst.emitters[i].vectorField = &it->second;
            }
        }
    }

    if (desc.autoActivate) {
        inst.events.Push({LumeXEventType::SystemStarted, "OnSystemStarted", 0, 0, inst.worldPos});
        if (desc.systemAsset.warmupTime > 0.0f) {
            const f32 dt = std::max(0.005f, desc.systemAsset.fixedTimestep);
            const u32 steps = std::min(120u, static_cast<u32>(desc.systemAsset.warmupTime / dt));
            for (u32 s = 0; s < steps; ++s) {
                inst.frameEvents.clear();
                for (u32 ei = 0; ei < inst.emitters.size(); ++ei) {
                    StepEmitter(inst, inst.emitters[ei], ei, dt, inst.quality);
                }
                if (!inst.frameEvents.empty()) ProcessEventHandlers(inst);
            }
        }
    }

    return {idx, inst.generation};
}

bool LumeXService::DestroyInstance(InstanceHandle handle) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    for (auto& em : inst->emitters) em.storage.Clear();
    inst->alive = false;
    ++inst->generation;
    if (inst->poolingEnabled) {
        m_pool.push_back(handle.index);
    } else {
        m_freeSlots.push_back(handle.index);
    }
    return true;
}

bool LumeXService::Activate(InstanceHandle handle, bool reset) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    if (reset) Reset(handle);
    inst->state = InstanceState::Running;
    inst->events.Push({LumeXEventType::SystemStarted, "OnSystemStarted", 0, 0, inst->worldPos});
    return true;
}

bool LumeXService::Deactivate(InstanceHandle handle, bool immediate) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    if (immediate) {
        for (auto& em : inst->emitters) em.storage.Clear();
        inst->state = InstanceState::Completed;
        inst->events.Push({LumeXEventType::SystemCompleted, "OnSystemCompleted", 0, 0, inst->worldPos});
    } else {
        for (auto& em : inst->emitters) em.emissionEnabled = false;
        inst->state = InstanceState::Completing;
    }
    return true;
}

bool LumeXService::Pause(InstanceHandle handle) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    if (inst->state == InstanceState::Running) inst->state = InstanceState::Paused;
    return true;
}

bool LumeXService::Resume(InstanceHandle handle) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    if (inst->state == InstanceState::Paused) inst->state = InstanceState::Running;
    return true;
}

bool LumeXService::Reset(InstanceHandle handle) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    inst->systemAge = 0.0f;
    inst->events.Clear();
    for (usize i = 0; i < inst->emitters.size(); ++i) {
        InitEmitterRuntime(inst->emitters[i], inst->emitters[i].config,
                           inst->asset.randomSeed + static_cast<u32>(i) * 977u);
    }
    return true;
}

bool LumeXService::SetWorldTransform(InstanceHandle handle, const Math::Vec3& pos,
                                     const Math::Vec3& rotEuler, const Math::Vec3& scale) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    inst->worldPos = pos;
    inst->worldRot = rotEuler;
    inst->worldScale = scale;
    return true;
}

bool LumeXService::SetPlaybackRate(InstanceHandle handle, f32 rate) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    inst->playbackRate = std::max(0.0f, rate);
    return true;
}

bool LumeXService::SetRandomSeed(InstanceHandle handle, u32 seed) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    inst->asset.randomSeed = seed;
    for (usize i = 0; i < inst->emitters.size(); ++i) {
        inst->emitters[i].rng.Seed(static_cast<u64>(seed) + i * 977ull);
    }
    return true;
}

bool LumeXService::SetLooping(InstanceHandle handle, bool looping) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    for (auto& em : inst->emitters) em.config.looping = looping;
    return true;
}

bool LumeXService::SetEmissionEnabled(InstanceHandle handle, bool enabled) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    for (auto& em : inst->emitters) em.emissionEnabled = enabled;
    return true;
}

bool LumeXService::SetEmitterEnabled(InstanceHandle handle, u32 emitterIndex, bool enabled) {
    SystemInstance* inst = Resolve(handle);
    if (!inst || emitterIndex >= inst->emitters.size()) return false;
    inst->emitters[emitterIndex].runtimeEnabled = enabled;
    return true;
}

bool LumeXService::SetEmitterSpawnRate(InstanceHandle handle, u32 emitterIndex, f32 rate) {
    SystemInstance* inst = Resolve(handle);
    if (!inst || emitterIndex >= inst->emitters.size()) return false;
    inst->emitters[emitterIndex].config.spawnRate = std::max(0.0f, rate);
    return true;
}

bool LumeXService::TriggerBurst(InstanceHandle handle, u32 emitterIndex, u32 count) {
    SystemInstance* inst = Resolve(handle);
    if (!inst || emitterIndex >= inst->emitters.size()) return false;
    auto& em = inst->emitters[emitterIndex];
    for (u32 i = 0; i < count; ++i) SpawnParticle(*inst, em, emitterIndex);
    return true;
}

bool LumeXService::SetQualityLevel(InstanceHandle handle, QualityLevel quality) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    inst->quality = quality;
    return true;
}

bool LumeXService::SetVisibility(InstanceHandle handle, bool visible) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    inst->visible = visible;
    return true;
}

bool LumeXService::SetParameter(InstanceHandle handle, const std::string& name, const ParameterValue& value) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    inst->parameters[name] = value;
    return true;
}

bool LumeXService::TryGetParameter(InstanceHandle handle, const std::string& name, ParameterValue& out) const {
    const SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    auto it = inst->parameters.find(name);
    if (it == inst->parameters.end()) return false;
    out = it->second;
    return true;
}

bool LumeXService::SendEvent(InstanceHandle handle, const LumeXEvent& event) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return false;
    return inst->events.Push(event);
}

void LumeXService::DrainEvents(InstanceHandle handle, std::vector<LumeXEvent>& outEvents) {
    SystemInstance* inst = Resolve(handle);
    if (!inst) return;
    inst->events.Drain(outEvents);
}

InstanceState LumeXService::GetState(InstanceHandle handle) const {
    const SystemInstance* inst = Resolve(handle);
    return inst ? inst->state : InstanceState::Failed;
}

LumeXStatistics LumeXService::GetStatistics(InstanceHandle handle) const {
    LumeXStatistics stats{};
    const SystemInstance* inst = Resolve(handle);
    if (!inst) return stats;
    for (const auto& em : inst->emitters) {
        if (em.runtimeEnabled) ++stats.activeEmitters;
        const auto ps = em.storage.Stats();
        stats.activeParticles += ps.activeCount;
        if (em.config.renderer == RendererKind::Volumetric) stats.volumetricParticles += ps.activeCount;
        else if (em.config.renderer == RendererKind::Mesh) stats.meshParticles += ps.activeCount;
        stats.allocatedParticleCapacity += ps.capacity;
        stats.droppedSpawns += ps.droppedSpawns;
        stats.cpuMemoryBytes += ps.memoryBytes;
    }
    stats.droppedEvents = inst->events.DroppedCount();
    stats.sampleTick = inst->tickCount;
    return stats;
}

u32 LumeXService::GetActiveParticleCount(InstanceHandle handle) const {
    const SystemInstance* inst = Resolve(handle);
    if (!inst) return 0;
    u32 total = 0;
    for (const auto& em : inst->emitters) total += em.storage.ActiveCount();
    return total;
}

u32 LumeXService::GetEmitterParticleCount(InstanceHandle handle, u32 emitterIndex) const {
    const SystemInstance* inst = Resolve(handle);
    if (!inst || emitterIndex >= inst->emitters.size()) return 0;
    return inst->emitters[emitterIndex].storage.ActiveCount();
}

f32 LumeXService::GetSystemAge(InstanceHandle handle) const {
    const SystemInstance* inst = Resolve(handle);
    return inst ? inst->systemAge : 0.0f;
}

void LumeXService::SpawnParticle(SystemInstance& sys, EmitterRuntime& em, u32 emitterIndex,
                                 const Math::Vec3* posOverride, const Math::Vec3* velSeed,
                                 f32 posJitter) {
    if (em.rng.NextFloat() > em.config.spawnProbability) return;
    ParticleCore::ParticleID pid = em.storage.Allocate();
    if (!pid.IsValid()) {
        sys.events.Push({LumeXEventType::CapacityReached, "OnCapacityReached", 0, 0, sys.worldPos});
        return;
    }

    const u32 s = pid.index;
    Math::Vec3 pos;
    if (posOverride) {
        pos = *posOverride;
        if (posJitter > 0.0f) pos = pos + em.rng.InUnitSphere() * posJitter;
    } else {
        const Math::Vec3 offset = SampleShapeOffset(em.config, em.rng);
        const Math::Vec3 origin = (em.config.simSpace == SimulationSpace::World) ? sys.worldPos : Math::Vec3{0, 0, 0};
        pos = origin + offset;
    }

    Math::Vec3 vel{
        em.rng.Range(em.config.velocityMin.x, em.config.velocityMax.x),
        em.rng.Range(em.config.velocityMin.y, em.config.velocityMax.y),
        em.rng.Range(em.config.velocityMin.z, em.config.velocityMax.z),
    };
    if (velSeed) vel = vel + *velSeed;

    em.storage.Vec3Data(em.attrPos)[s] = pos;
    em.storage.Vec3Data(em.attrPrevPos)[s] = pos;
    em.storage.Vec3Data(em.attrVel)[s] = vel;
    em.storage.FloatData(em.attrAge)[s] = 0.0f;

    // Primary (shape-sampled) spawns can generate spawn events; event-driven
    // spawns (posOverride set) never do, which bounds secondary cascades.
    if (!posOverride && em.config.generateSpawnEvents) {
        sys.frameEvents.push_back(
            {LumeXEventType::ParticleSpawned, "OnSpawn", emitterIndex, s, pos, {0.0f, 1.0f, 0.0f}, vel});
    }
    const f32 lifetimeScale = ParamFloat(sys.parameters, "LifetimeScale", 1.0f);
    em.storage.FloatData(em.attrLife)[s] =
        std::max(0.01f, em.rng.Range(em.config.lifetimeMin, em.config.lifetimeMax) *
                            std::max(0.01f, lifetimeScale));
    em.storage.Vec4Data(em.attrColor)[s] = em.config.colorStart;
    const Math::Vec2 baseSize{
        em.rng.Range(em.config.spriteSizeMin.x, em.config.spriteSizeMax.x),
        em.rng.Range(em.config.spriteSizeMin.y, em.config.spriteSizeMax.y),
    };
    em.storage.Vec2Data(em.attrBaseSize)[s] = baseSize;
    em.storage.Vec2Data(em.attrSize)[s] = baseSize;
    em.storage.FloatData(em.attrRot)[s] = em.rng.Range(0.0f, kTwoPi);
    constexpr f32 kDegToRad = 0.017453292519943295f;
    em.storage.Vec3Data(em.attrRot3D)[s] = {
        em.rng.Range(em.config.rotation3DMinDeg.x, em.config.rotation3DMaxDeg.x) * kDegToRad,
        em.rng.Range(em.config.rotation3DMinDeg.y, em.config.rotation3DMaxDeg.y) * kDegToRad,
        em.rng.Range(em.config.rotation3DMinDeg.z, em.config.rotation3DMaxDeg.z) * kDegToRad,
    };
    em.storage.Vec3Data(em.attrAngVel)[s] = {
        em.rng.Range(em.config.angularVelocityMinDeg.x, em.config.angularVelocityMaxDeg.x) * kDegToRad,
        em.rng.Range(em.config.angularVelocityMinDeg.y, em.config.angularVelocityMaxDeg.y) * kDegToRad,
        em.rng.Range(em.config.angularVelocityMinDeg.z, em.config.angularVelocityMaxDeg.z) * kDegToRad,
    };
    em.storage.FloatData(em.attrDensity)[s] = em.config.volumetricDensityMultiplier;
    em.storage.FloatData(em.attrEmission)[s] = em.config.volumetricEmissionMultiplier;
    em.storage.FloatData(em.attrTemperature)[s] = em.config.volumetricTemperatureScale;
}

void LumeXService::StepEmitter(SystemInstance& sys, EmitterRuntime& em, u32 emitterIndex, f32 dt,
                               QualityLevel quality) {
    if (!em.runtimeEnabled) return;
    em.age += dt;

    // 1. Spawning (fractional accumulator + bursts)
    const bool withinDelay = em.age >= em.config.startDelay;
    const bool withinDuration = em.config.looping || (em.age - em.config.startDelay) <= em.config.duration;
    if (em.emissionEnabled && withinDelay && withinDuration && sys.state == InstanceState::Running) {
        const f32 effectiveRate = em.config.spawnRate * QualitySpawnScale(quality) *
                                  std::max(0.0f, ParamFloat(sys.parameters, "SpawnRateScale", 1.0f));
        em.spawnAccumulator += effectiveRate * dt;
        const u32 toSpawn = static_cast<u32>(em.spawnAccumulator);
        em.spawnAccumulator -= static_cast<f32>(toSpawn);
        for (u32 i = 0; i < toSpawn; ++i) SpawnParticle(sys, em, emitterIndex);

        for (usize b = 0; b < em.config.bursts.size(); ++b) {
            const auto& burst = em.config.bursts[b];
            const f32 localT = em.age - em.config.startDelay;
            while (em.burstFiredCounts[b] < burst.repeatCount &&
                   localT >= burst.timeSeconds + static_cast<f32>(em.burstFiredCounts[b]) * burst.repeatInterval) {
                for (u32 i = 0; i < burst.count; ++i) SpawnParticle(sys, em, emitterIndex);
                ++em.burstFiredCounts[b];
            }
        }
    }

    // 2. Update & expire alive particles
    auto* posArr = em.storage.Vec3Data(em.attrPos);
    auto* prevArr = em.storage.Vec3Data(em.attrPrevPos);
    auto* velArr = em.storage.Vec3Data(em.attrVel);
    auto* ageArr = em.storage.FloatData(em.attrAge);
    auto* lifeArr = em.storage.FloatData(em.attrLife);
    auto* colArr = em.storage.Vec4Data(em.attrColor);
    auto* sizeArr = em.storage.Vec2Data(em.attrSize);
    const auto* baseSizeArr = em.storage.Vec2Data(em.attrBaseSize);
    auto* rotArr = em.storage.FloatData(em.attrRot);
    auto* rot3DArr = em.storage.Vec3Data(em.attrRot3D);
    auto* angVelArr = em.storage.Vec3Data(em.attrAngVel);
    auto* densityArr = em.storage.FloatData(em.attrDensity);
    auto* emissionArr = em.storage.FloatData(em.attrEmission);
    auto* tempArr = em.storage.FloatData(em.attrTemperature);

    const f32 gravityScale = ParamFloat(sys.parameters, "GravityScale", 1.0f);
    const Math::Vec3 windParam = ParamVec3(sys.parameters, "Wind", Math::Vec3{0.0f, 0.0f, 0.0f});
    const f32 dragScale = std::max(0.0f, ParamFloat(sys.parameters, "DragScale", 1.0f));
    const f32 sizeScale = std::max(0.0f, ParamFloat(sys.parameters, "SizeScale", 1.0f));
    const Math::Vec4 tint = ParamVec4(sys.parameters, "ColorTint", Math::Vec4{1, 1, 1, 1});

    std::vector<ParticleCore::ParticleID> toKill;
    const auto& alive = em.storage.AliveSlots();
    for (u32 slot : alive) {
        ageArr[slot] += dt;
        if (ageArr[slot] >= lifeArr[slot]) {
            if (em.config.generateDeathEvents) {
                sys.frameEvents.push_back({LumeXEventType::ParticleDeath, "OnDeath", emitterIndex, slot,
                                           posArr[slot], {0.0f, 1.0f, 0.0f}, velArr[slot]});
            }
            toKill.push_back({slot, em.storage.GenerationOf(slot)});
            continue;
        }

        prevArr[slot] = posArr[slot];
        Math::Vec3 accel = em.config.gravity * gravityScale + em.config.wind + windParam;
        if (em.config.curlNoiseAmplitude > 0.0f) {
            // Divergence-free fractal curl noise: incompressible turbulence that
            // makes smoke/fire swirl and fold instead of collapsing to sinks.
            const Math::Vec3 sample = posArr[slot] * em.config.curlNoiseFrequency;
            accel = accel +
                    Math::CurlNoiseFbm3(sample, em.config.curlNoiseOctaves) * em.config.curlNoiseAmplitude;
        }
        if (em.config.vortexStrength != 0.0f) {
            const Math::Vec3 rel = posArr[slot] - sys.worldPos;
            accel = accel + Math::Vec3{-rel.z, 0.0f, rel.x} * em.config.vortexStrength;
        }
        if (em.config.radialForceStrength != 0.0f) {
            const Math::Vec3 rel = posArr[slot] - sys.worldPos;
            const f32 len = std::max(0.001f, std::sqrt(rel.x * rel.x + rel.y * rel.y + rel.z * rel.z));
            accel = accel + rel * (em.config.radialForceStrength / len);
        }

        // Vector field (flow field): force contribution now, velocity-match after.
        Math::Vec3 vfVec{0.0f, 0.0f, 0.0f};
        f32 vfTight = 0.0f;
        if (em.vectorField) {
            const Math::Vec3 vfOrigin =
                (em.config.simSpace == SimulationSpace::World) ? sys.worldPos : Math::Vec3{0.0f, 0.0f, 0.0f};
            vfVec = em.vectorField->Sample(posArr[slot] - vfOrigin) * em.config.vectorFieldIntensity;
            vfTight = std::clamp(em.config.vectorFieldTightness, 0.0f, 1.0f);
            accel = accel + vfVec * (1.0f - vfTight);
        }

        velArr[slot] = velArr[slot] + accel * dt;
        const f32 dragMul = std::max(0.0f, 1.0f - em.config.drag * dragScale * dt);
        velArr[slot] = velArr[slot] * dragMul;
        if (vfTight > 0.0f) {
            // Drive velocity toward the field value; tightness 1 matches exactly.
            velArr[slot] = velArr[slot] + (vfVec - velArr[slot]) * vfTight;
        }
        posArr[slot] = posArr[slot] + velArr[slot] * dt;
        rot3DArr[slot] = rot3DArr[slot] + angVelArr[slot] * dt;
        rotArr[slot] += angVelArr[slot].z * dt;

        // Plane collision
        if (em.config.enablePlaneCollision && posArr[slot].y < em.config.collisionPlaneY) {
            posArr[slot].y = em.config.collisionPlaneY;
            if (em.config.generateCollisionEvents) {
                sys.frameEvents.push_back({LumeXEventType::ParticleCollision, "OnCollision", emitterIndex, slot,
                                           posArr[slot], {0.0f, 1.0f, 0.0f}, velArr[slot]});
            }
            if (em.config.killOnCollision) {
                if (em.config.generateDeathEvents) {
                    sys.frameEvents.push_back({LumeXEventType::ParticleDeath, "OnDeath", emitterIndex, slot,
                                               posArr[slot], {0.0f, 1.0f, 0.0f}, velArr[slot]});
                }
                toKill.push_back({slot, em.storage.GenerationOf(slot)});
                continue;
            }
            if (velArr[slot].y < 0.0f) {
                velArr[slot].y = -velArr[slot].y * em.config.collisionRestitution;
                velArr[slot].x *= (1.0f - em.config.collisionFriction);
                velArr[slot].z *= (1.0f - em.config.collisionFriction);
            }
        }

        const f32 t = std::clamp(ageArr[slot] / lifeArr[slot], 0.0f, 1.0f);
        Math::Vec4 col = em.config.colorGradient.IsEmpty()
                             ? em.config.colorStart + (em.config.colorEnd - em.config.colorStart) * t
                             : em.config.colorGradient.Evaluate(t);
        if (!em.config.alphaCurve.IsEmpty()) {
            col.w *= std::max(0.0f, em.config.alphaCurve.Evaluate(t));
        }
        colArr[slot] = {col.x * tint.x, col.y * tint.y, col.z * tint.z, col.w * tint.w};

        const f32 sizeCurve = em.config.sizeCurve.IsEmpty() ? 1.0f : em.config.sizeCurve.Evaluate(t);
        sizeArr[slot] = baseSizeArr[slot] * (sizeCurve * sizeScale);
        const f32 dCurve = em.config.densityCurve.IsEmpty()
                               ? (em.config.alphaCurve.IsEmpty() ? (1.0f - t) : std::max(0.0f, em.config.alphaCurve.Evaluate(t)))
                               : std::max(0.0f, em.config.densityCurve.Evaluate(t));
        densityArr[slot] = em.config.volumetricDensityMultiplier * dCurve;
        const f32 eCurve = em.config.emissionCurve.IsEmpty() ? (1.0f - t) : std::max(0.0f, em.config.emissionCurve.Evaluate(t));
        emissionArr[slot] = em.config.volumetricEmissionMultiplier * eCurve;
        const f32 tCurve = em.config.temperatureCurve.IsEmpty() ? (1.0f - t * 0.7f) : std::max(0.0f, em.config.temperatureCurve.Evaluate(t));
        tempArr[slot] = em.config.volumetricTemperatureScale * tCurve;
    }

    for (const auto& pid : toKill) {
        em.storage.Free(pid);
    }
}

void LumeXService::ProcessEventHandlers(SystemInstance& sys) {
    for (u32 ei = 0; ei < sys.emitters.size(); ++ei) {
        EmitterRuntime& em = sys.emitters[ei];
        if (!em.runtimeEnabled || em.config.eventHandlers.empty()) continue;
        for (const auto& h : em.config.eventHandlers) {
            if (!h.enabled) continue;
            u32 handled = 0;
            for (const auto& ev : sys.frameEvents) {
                if (ev.type != h.eventType) continue;
                if (!h.sourceEmitterId.empty()) {
                    if (ev.emitterIndex >= sys.emitters.size() ||
                        sys.emitters[ev.emitterIndex].config.id != h.sourceEmitterId) {
                        continue;
                    }
                }
                if (handled >= h.maxEventsPerFrame) break;
                ++handled;

                const u32 lo = h.spawnCountMin;
                const u32 hi = std::max(h.spawnCountMin, h.spawnCountMax);
                const u32 count = (hi > lo) ? std::min(hi, lo + static_cast<u32>(em.rng.NextFloat() *
                                                                     static_cast<f32>(hi - lo + 1)))
                                            : lo;
                const Math::Vec3 seed = ev.velocity * h.inheritVelocity;
                const Math::Vec3* velSeed = (h.inheritVelocity != 0.0f) ? &seed : nullptr;
                for (u32 i = 0; i < count; ++i) {
                    SpawnParticle(sys, em, ei, &ev.position, velSeed, h.inheritPositionJitter);
                }
            }
        }
    }
}

void LumeXService::Tick(f32 deltaTime) {
    if (deltaTime <= 0.0f) return;
    const f32 clampedDt = std::min(deltaTime, 0.1f);  // bounded catch-up

    for (usize i = 0; i < m_instances.size(); ++i) {
        auto& inst = m_instances[i];
        if (!inst.alive || (inst.state != InstanceState::Running && inst.state != InstanceState::Completing)) {
            continue;
        }

        const f32 dt = clampedDt * inst.playbackRate;
        inst.systemAge += dt;
        ++inst.tickCount;

        // Pass 1: step every emitter, generating this tick's events.
        inst.frameEvents.clear();
        for (u32 ei = 0; ei < inst.emitters.size(); ++ei) {
            StepEmitter(inst, inst.emitters[ei], ei, dt, inst.quality);
        }
        // Pass 2: handlers spawn secondary particles from those events.
        if (!inst.frameEvents.empty()) ProcessEventHandlers(inst);

        u32 totalAlive = 0;
        for (auto& em : inst.emitters) {
            totalAlive += em.storage.ActiveCount();
        }

        if (inst.state == InstanceState::Completing && totalAlive == 0) {
            inst.state = InstanceState::Completed;
            inst.events.Push({LumeXEventType::SystemCompleted, "OnSystemCompleted", 0, 0, inst.worldPos});
            if (inst.autoDestroy) {
                DestroyInstance({static_cast<u32>(i), inst.generation});
            }
        }
    }
}

void LumeXService::CollectRenderSprites(InstanceHandle handle,
                                        std::vector<RenderParticleSprite>& outSprites) const {
    const SystemInstance* inst = Resolve(handle);
    if (!inst || !inst->visible) return;
    for (u32 emitterIndex = 0; emitterIndex < inst->emitters.size(); ++emitterIndex) {
        const auto& em = inst->emitters[emitterIndex];
        if (!em.runtimeEnabled) continue;
        const auto* posArr = em.storage.Vec3Data(em.attrPos);
        const auto* prevPosArr = em.storage.Vec3Data(em.attrPrevPos);
        const auto* velArr = em.storage.Vec3Data(em.attrVel);
        const auto* colArr = em.storage.Vec4Data(em.attrColor);
        const auto* szArr = em.storage.Vec2Data(em.attrSize);
        const auto* rotArr = em.storage.FloatData(em.attrRot);
        const auto* rot3DArr = em.storage.Vec3Data(em.attrRot3D);
        const auto* angVelArr = em.storage.Vec3Data(em.attrAngVel);
        const auto* densityArr = em.storage.FloatData(em.attrDensity);
        const auto* emissionArr = em.storage.FloatData(em.attrEmission);
        const auto* tempArr = em.storage.FloatData(em.attrTemperature);
        const auto* ageArr = em.storage.FloatData(em.attrAge);
        const auto* lifeArr = em.storage.FloatData(em.attrLife);
        for (u32 s : em.storage.AliveSlots()) {
            RenderParticleSprite sp;
            sp.position = posArr[s];
            sp.color = colArr[s];
            sp.size = szArr[s];
            sp.rotation = rotArr[s];
            sp.rotation3D = rot3DArr[s];
            sp.angularVelocity = angVelArr[s];
            sp.anisotropicScale = em.config.volumetricAnisotropicScale;
            sp.density = densityArr[s];
            sp.emission = emissionArr[s];
            sp.temperature = tempArr[s];
            sp.normalizedAge = std::clamp(ageArr[s] / std::max(0.001f, lifeArr[s]), 0.0f, 1.0f);
            sp.subImageIndex = FlipbookSubImageIndex(ageArr[s], lifeArr[s], em.config.flipbookCols,
                                                     em.config.flipbookRows, em.config.flipbookFps);
            sp.renderer = em.config.renderer;
            sp.emitterIndex = emitterIndex;
            sp.instanceIndex = handle.index;
            sp.emitterOrigin = inst->worldPos;
            sp.previousPosition = prevPosArr[s];
            sp.velocity = velArr[s];
            sp.emitterConfig = &em.config;
            outSprites.push_back(sp);
        }
    }
}

usize LumeXService::ActiveInstanceCount() const {
    usize c = 0;
    for (const auto& inst : m_instances) {
        if (inst.alive) ++c;
    }
    return c;
}

}  // namespace Luma::LumeX
