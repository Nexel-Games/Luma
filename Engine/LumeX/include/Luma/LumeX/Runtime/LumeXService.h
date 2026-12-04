#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Core/LumeXTypes.h"
#include "Luma/ParticleCore/ParticleCoreTypes.h"

namespace Luma::LumeX {

struct SpawnDesc {
    LumeXSystemAsset systemAsset;
    Math::Vec3 worldPosition{0.0f, 0.0f, 0.0f};
    Math::Vec3 worldRotationEuler{0.0f, 0.0f, 0.0f};
    Math::Vec3 worldScale{1.0f, 1.0f, 1.0f};
    SimulationTarget simulationTarget = SimulationTarget::Auto;
    bool autoActivate = true;
    bool autoDestroy = false;
    bool enablePooling = true;
    f32 playbackRate = 1.0f;
    u32 randomSeed = 0;
};

struct RenderParticleSprite {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    Math::Vec2 size{0.25f, 0.25f};
    f32 rotation = 0.0f;
    f32 normalizedAge = 0.0f;
};

// Public C++ runtime service for LumeX effects.
// Manages system instances, emitter simulation, fractional spawning, bursts,
// shapes, forces, collisions, events, parameter overrides, and pooling.
class LumeXService {
public:
    InstanceHandle CreateInstance(const SpawnDesc& desc);
    bool DestroyInstance(InstanceHandle handle);

    bool Activate(InstanceHandle handle, bool reset = false);
    bool Deactivate(InstanceHandle handle, bool immediate = false);
    bool Pause(InstanceHandle handle);
    bool Resume(InstanceHandle handle);
    bool Reset(InstanceHandle handle);

    bool SetWorldTransform(InstanceHandle handle, const Math::Vec3& pos,
                           const Math::Vec3& rotEuler = {0.0f, 0.0f, 0.0f},
                           const Math::Vec3& scale = {1.0f, 1.0f, 1.0f});
    bool SetPlaybackRate(InstanceHandle handle, f32 rate);
    bool SetRandomSeed(InstanceHandle handle, u32 seed);
    bool SetLooping(InstanceHandle handle, bool looping);
    bool SetEmissionEnabled(InstanceHandle handle, bool enabled);
    bool SetEmitterEnabled(InstanceHandle handle, u32 emitterIndex, bool enabled);
    bool SetEmitterSpawnRate(InstanceHandle handle, u32 emitterIndex, f32 rate);
    bool TriggerBurst(InstanceHandle handle, u32 emitterIndex, u32 count);
    bool SetQualityLevel(InstanceHandle handle, QualityLevel quality);
    bool SetVisibility(InstanceHandle handle, bool visible);

    bool SetParameter(InstanceHandle handle, const std::string& name, const ParameterValue& value);
    bool TryGetParameter(InstanceHandle handle, const std::string& name, ParameterValue& out) const;

    bool SendEvent(InstanceHandle handle, const LumeXEvent& event);
    void DrainEvents(InstanceHandle handle, std::vector<LumeXEvent>& outEvents);

    InstanceState GetState(InstanceHandle handle) const;
    LumeXStatistics GetStatistics(InstanceHandle handle) const;
    u32 GetActiveParticleCount(InstanceHandle handle) const;
    u32 GetEmitterParticleCount(InstanceHandle handle, u32 emitterIndex) const;
    f32 GetSystemAge(InstanceHandle handle) const;

    void Tick(f32 deltaTime);
    void CollectRenderSprites(InstanceHandle handle, std::vector<RenderParticleSprite>& outSprites) const;

    usize ActiveInstanceCount() const;
    usize PooledInstanceCount() const { return m_pool.size(); }

private:
    struct EmitterRuntime {
        LumeXEmitterAsset config;
        bool runtimeEnabled = true;
        bool emissionEnabled = true;
        f32 age = 0.0f;
        f32 spawnAccumulator = 0.0f;
        std::vector<u32> burstFiredCounts;
        ParticleCore::ParticleLayout layout;
        ParticleCore::ParticleStorage storage;
        ParticleCore::ParticleRandom rng;

        // Attribute indices in ParticleStorage
        u32 attrPos = 0;
        u32 attrPrevPos = 0;
        u32 attrVel = 0;
        u32 attrAge = 0;
        u32 attrLife = 0;
        u32 attrColor = 0;
        u32 attrSize = 0;
        u32 attrRot = 0;
    };

    struct SystemInstance {
        u32 generation = 1;
        bool alive = false;
        bool visible = true;
        bool autoDestroy = false;
        bool poolingEnabled = true;
        InstanceState state = InstanceState::Inactive;
        QualityLevel quality = QualityLevel::High;
        LumeXSystemAsset asset;
        Math::Vec3 worldPos{0.0f, 0.0f, 0.0f};
        Math::Vec3 worldRot{0.0f, 0.0f, 0.0f};
        Math::Vec3 worldScale{1.0f, 1.0f, 1.0f};
        f32 playbackRate = 1.0f;
        f32 systemAge = 0.0f;
        u64 tickCount = 0;
        std::vector<EmitterRuntime> emitters;
        std::unordered_map<std::string, ParameterValue> parameters;
        ParticleCore::BoundedEventQueue<LumeXEvent> events{65536};
    };

    SystemInstance* Resolve(InstanceHandle handle);
    const SystemInstance* Resolve(InstanceHandle handle) const;
    static void InitEmitterRuntime(EmitterRuntime& em, const LumeXEmitterAsset& cfg, u32 seed);
    static void SpawnParticle(SystemInstance& sys, EmitterRuntime& em);
    static void StepEmitter(SystemInstance& sys, EmitterRuntime& em, f32 dt, QualityLevel quality);

    std::vector<SystemInstance> m_instances;
    std::vector<u32> m_freeSlots;
    std::vector<u32> m_pool;
};

}  // namespace Luma::LumeX
