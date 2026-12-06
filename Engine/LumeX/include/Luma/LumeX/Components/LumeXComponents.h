#pragma once

#include <string>
#include <unordered_map>

#include "Luma/Core/Types.h"
#include "Luma/LumeX/Core/LumeXTypes.h"
#include "Luma/Math/Math.h"

namespace Luma::LumeX {

// Per-instance user-parameter overrides (Niagara component "Override
// Parameters"). Only parameters the artist changed are stored; everything else
// follows the system asset's defaults, so template updates still flow through.
struct LumeXParameterOverrides {
    std::unordered_map<std::string, ParameterValue> values;
};

struct LumeXComponent {
    std::string systemAsset;
    std::string templatePreset = "FX_Fire";
    bool enabled = true;
    SimulationTarget simulationTarget = SimulationTarget::Auto;
    bool autoActivate = true;
    bool autoDestroy = false;
    bool looping = true;
    f32 playbackSpeed = 1.0f;
    u32 maxParticles = 4096;
    f32 warmupSeconds = 0.0f;
    u32 randomSeed = 1337;
    QualityLevel qualityLevel = QualityLevel::High;
    bool enableDistanceCulling = true;
    f32 maxCullDistance = 150.0f;
    bool enablePooling = true;
    bool visible = true;
    LumeXParameterOverrides userParameters;

    // Runtime telemetry
    u32 activeParticles = 0;
    u32 activeEmitters = 0;
    InstanceHandle runtimeHandle{};
};

struct LumeXEmitterComponent {
    bool enabled = true;
    f32 spawnRate = 25.0f;
    u32 maxParticles = 2048;
    EmitterShape shape = EmitterShape::Point;
    Math::Vec4 colorStart{1.0f, 1.0f, 1.0f, 1.0f};
    Math::Vec4 colorEnd{1.0f, 1.0f, 1.0f, 0.0f};
};

struct LumeXForceComponent {
    bool enabled = true;
    f32 strength = 10.0f;
    f32 radius = 10.0f;
    Math::Vec3 direction{0.0f, 1.0f, 0.0f};
};

struct LumeXKillVolumeComponent {
    bool active = true;
    Math::Vec3 halfExtents{5.0f, 5.0f, 5.0f};
    bool invert = false;
};

struct LumeXCollisionComponent {
    bool enabled = true;
    f32 restitution = 0.4f;
    f32 friction = 0.2f;
    bool killOnCollision = false;
};

struct LumeXTrailComponent {
    bool enabled = true;
    f32 width = 0.25f;
    f32 lifetime = 0.4f;
    f32 minSegmentLength = 0.1f;
};

struct LumeXBeamComponent {
    bool enabled = true;
    Math::Vec3 targetOffset{0.0f, 0.0f, 10.0f};
    f32 width = 0.2f;
    f32 noiseAmplitude = 0.15f;
    u32 segments = 16;
};

struct LumeXWeatherComponent {
    bool enabled = true;
    std::string preset = "FX_Rain";
    Math::Vec3 halfExtents{15.0f, 8.0f, 15.0f};
    f32 intensity = 1.0f;
};

}  // namespace Luma::LumeX
