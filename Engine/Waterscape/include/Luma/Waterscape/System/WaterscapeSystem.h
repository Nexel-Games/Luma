#pragma once

#include <memory>
#include <string_view>
#include <unordered_map>

#include "Luma/CRXSH/Water/GerstnerWaveField.hpp"
#include "Luma/CRXSH/Water/ShallowWaterSimulator.hpp"
#include "Luma/Math/Math.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSystems.h"
#include "Luma/Waterscape/Components/WaterComponents.h"

namespace Luma::Waterscape {

struct BuoyancyStepResult {
    bool applied = false;
    Math::Vec3 netForce{0.0f, 0.0f, 0.0f};
    Math::Vec3 netTorque{0.0f, 0.0f, 0.0f};
    f32 submergedFraction = 0.0f;
};

struct UnderwaterCameraState {
    bool active = false;
    bool submerged = false;
    f32 weight = 0.0f;
    f32 surfaceY = 0.0f;
    f32 submersionDepth = 0.0f;
    Entity waterBody = kNullEntity;
    WaterBodyComponent body;
    UnderwaterEffectsComponent settings;
};

// Scene-level water & buoyancy simulation system.
// Adapts CRXSH's GerstnerWaveField, ShallowWaterSimulator, and Archimedes
// pontoon buoyancy over PhysicsSceneSystem's live CRXSH::PhysicsWorld.
class WaterscapeSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.Waterscape"; }

    void OnPlayBegin(Scene& scene) override;
    void OnPlayEnd(Scene& scene) override;
    void FixedUpdate(Scene& scene, f64 seconds) override;
    void Update(Scene& scene, f64 seconds) override;

    // --- Queries ---
    static bool IsPointExcluded(const Scene& scene, const Math::Vec3& point);
    static Entity FindWaterBody(const Scene& scene, const Math::Vec3& point,
                                std::string_view kindFilter = "Any");
    static f32 SampleWaterHeight(const Scene& scene, Entity waterBody,
                                 const Math::Vec3& point, f64 time);
    static Math::Vec3 SampleWaterNormal(const Scene& scene, Entity waterBody,
                                        const Math::Vec3& point, f64 time);
    static Math::Vec3 SampleWaterFlow(const Scene& scene, Entity waterBody,
                                      const Math::Vec3& point, f32 depth, f64 time);
    static bool IsUnderwater(const Scene& scene, const Math::Vec3& point,
                             Entity* outBody = nullptr, bool includeCrests = true,
                             f64 time = 0.0);
    static bool EvaluateCameraUnderwater(const Scene& scene, const Math::Vec3& cameraPos,
                                         f64 time, bool prevUnderwater,
                                         UnderwaterCameraState& outState);

    // --- Actions ---
    static bool SetWaterLevel(Scene& scene, Entity waterBody, f32 level);
    static bool SetWaterFlowSpeed(Scene& scene, Entity waterBody, f32 speed);
    static bool SetWaveIntensity(Scene& scene, Entity waterBody, f32 intensity);
    bool AddWaterDisturbance(Scene& scene, Entity waterBody, const Math::Vec3& point,
                             f32 strength, f32 radius = 2.0f);

    // Computes and applies real Archimedes buoyancy + drag + flow forces & torques
    // to `bodyEntity` via CRXSH's PhysicsSceneSystem. Never applies an unconditional
    // upward force when above water or inside a WaterExclusionVolume.
    BuoyancyStepResult ApplyBuoyancyToEntity(Scene& scene, Entity bodyEntity,
                                             Entity waterBody, f64 dt);

    f64 ElapsedTime(const Scene& scene) const;

    static CRXSH::Water::GerstnerWaveField BuildWaveField(const WaterBodyComponent& wb, f32 baseWorldY = 0.0f);

private:
    struct Session {
        f64 time = 0.0;
        std::unique_ptr<CRXSH::Water::ShallowWaterSimulator> ripples;
        std::unordered_map<u32, Math::Vec3> prevInteractionPositions;
    };
    std::unordered_map<const Scene*, Session> m_sessions;
};

WaterscapeSystem* ActiveWaterscapeSystem(Scene& scene);
[[nodiscard]] RegistrationToken RegisterWaterscapeSystem(SceneSystemRegistry& registry);

}  // namespace Luma::Waterscape
