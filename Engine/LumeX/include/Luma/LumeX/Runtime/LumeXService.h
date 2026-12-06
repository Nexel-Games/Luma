#pragma once

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Core/LumeXTypes.h"
#include "Luma/ParticleCore/ParticleCoreTypes.h"

namespace Luma::LumeX {

// Flipbook / sub-UV: map a particle's age onto a continuous frame index in
// [0, cols*rows). The sprite shader floors this to pick a tile. Two modes:
//   fps > 0  -> loop the sheet at a real frame rate (fmod wraps)
//   fps <= 0 -> play the whole sheet exactly once across the particle's life
// A single-frame sheet (cols*rows <= 1) always returns 0. Returned value is
// clamped below cols*rows so the final frame holds instead of wrapping to 0.
// Uniform effect scale from an actor's scale (mean of |x|,|y|,|z|).
f32 LumeXUniformScale(const Math::Vec3& scale);
// Scales an emitter's lengths, speeds, accelerations, sprite sizes and noise
// scale by `s` (actor scale); lifetimes and rates are unchanged.
void ScaleLumeXEmitter(LumeXEmitterAsset& emitter, f32 s);

inline f32 FlipbookSubImageIndex(f32 age, f32 life, u32 cols, u32 rows, f32 fps, f32 phase = 0.0f) {
    const f32 totalFrames = static_cast<f32>((cols == 0 ? 1u : cols) * (rows == 0 ? 1u : rows));
    if (totalFrames <= 1.0f) return 0.0f;
    const f32 eps = 1e-4f;
    // `phase` (0..1) offsets the sequence per particle so neighbours do not
    // flicker in lockstep; the index wraps around the sheet.
    const f32 offset = phase * totalFrames;
    if (fps > 0.0f) {
        f32 idx = std::fmod(age * fps + offset, totalFrames);
        if (idx < 0.0f) idx += totalFrames;
        return idx;
    }
    const f32 nt = (life > 0.0f) ? (age / life) : 0.0f;
    const f32 clamped = nt < 0.0f ? 0.0f : (nt > 1.0f ? 1.0f : nt);
    if (offset > 0.0f) return std::min(std::fmod(clamped * totalFrames + offset, totalFrames), totalFrames - eps);
    return std::min(clamped * totalFrames, totalFrames - eps);
}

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
    // Vector fields referenced by emitters (LumeXEmitterAsset::vectorFieldPath),
    // resolved by the host from its asset registry. The runtime does no file I/O;
    // it samples whatever baked fields are supplied here, keyed by path.
    std::unordered_map<std::string, LumeXVectorFieldAsset> resolvedVectorFields;
};

// Render snapshot for all emitter kinds. The historical name is retained for
// source compatibility with scene and editor callers.
struct RenderParticleSprite {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    Math::Vec2 size{0.25f, 0.25f};
    f32 rotation = 0.0f;
    f32 normalizedAge = 0.0f;
    // Continuous flipbook frame index in [0, cols*rows); the sprite renderer
    // floors it to select a sub-UV tile. See FlipbookSubImageIndex.
    f32 subImageIndex = 0.0f;
    // Preserve emitter render intent across the simulation-to-render handoff.
    RendererKind renderer = RendererKind::Sprite;
    u32 emitterIndex = 0;
    u32 instanceIndex = 0;
    Math::Vec3 emitterOrigin{0.0f, 0.0f, 0.0f};
    Math::Vec3 previousPosition{0.0f, 0.0f, 0.0f};
    Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
    Math::Vec3 rotation3D{0.0f, 0.0f, 0.0f};
    Math::Vec3 angularVelocity{0.0f, 0.0f, 0.0f};
    Math::Vec3 anisotropicScale{1.0f, 1.0f, 1.0f};
    f32 density = 1.0f;
    f32 emission = 1.0f;
    f32 temperature = 1.0f;
    // Valid while the owning service instance is alive and unchanged; render
    // consumers use this snapshot before the next simulation tick.
    const LumeXEmitterAsset* emitterConfig = nullptr;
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
    // Make the instance's user parameters match `overrides` on top of the system
    // asset's defaults (a parameter missing from `overrides` reverts to its
    // default). Bound emitter configs are re-resolved once if anything changed.
    // Cheap when nothing changed, so hosts may call it every frame.
    bool SyncParameterOverrides(InstanceHandle handle,
                                const std::unordered_map<std::string, ParameterValue>& overrides);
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
        // Resolved vector field for this emitter, or null. Points into the owning
        // SystemInstance::vectorFields (node-based map → stable address).
        const LumeXVectorFieldAsset* vectorField = nullptr;

        // Attribute indices in ParticleStorage
        u32 attrPos = 0;
        u32 attrPrevPos = 0;
        u32 attrVel = 0;
        u32 attrAge = 0;
        u32 attrLife = 0;
        u32 attrColor = 0;
        u32 attrSize = 0;
        u32 attrBaseSize = 0;
        u32 attrRot = 0;
        u32 attrRot3D = 0;
        u32 attrAngVel = 0;
        u32 attrDensity = 0;
        u32 attrEmission = 0;
        u32 attrTemperature = 0;
        u32 attrFlipbookPhase = 0;  // 0..1 flipbook start offset (Random Start Frame)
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
        std::unordered_map<std::string, LumeXVectorFieldAsset> vectorFields;
        std::unordered_map<std::string, ParameterValue> parameters;
        ParticleCore::BoundedEventQueue<LumeXEvent> events{65536};
        // Events generated this tick (death / collision / spawn), consumed by
        // emitter event handlers in the same tick to spawn secondary particles.
        // Separate from `events`, which is the gameplay-facing queue drained by
        // DrainEvents.
        std::vector<LumeXEvent> frameEvents;
    };

    SystemInstance* Resolve(InstanceHandle handle);
    const SystemInstance* Resolve(InstanceHandle handle) const;
    static void InitEmitterRuntime(EmitterRuntime& em, const LumeXEmitterAsset& cfg, u32 seed);
    // Re-derive every emitter config from the asset + current user parameters.
    static void ReapplyParameterBindings(SystemInstance& inst);
    // Spawn one particle into `em`. When `posOverride` is set the particle is
    // placed at that world position (plus optional jitter) instead of sampling
    // the emitter shape; when `velSeed` is set it is added to the randomized
    // initial velocity. Both are used by event-driven (sub-emitter) spawning.
    static void SpawnParticle(SystemInstance& sys, EmitterRuntime& em, u32 emitterIndex,
                              const Math::Vec3* posOverride = nullptr,
                              const Math::Vec3* velSeed = nullptr, f32 posJitter = 0.0f);
    static void StepEmitter(SystemInstance& sys, EmitterRuntime& em, u32 emitterIndex, f32 dt,
                            QualityLevel quality);
    // After all emitters have stepped, spawn secondary particles for each
    // emitter's event handlers from the events generated this tick.
    static void ProcessEventHandlers(SystemInstance& sys);

    std::vector<SystemInstance> m_instances;
    std::vector<u32> m_freeSlots;
    std::vector<u32> m_pool;
};

}  // namespace Luma::LumeX
