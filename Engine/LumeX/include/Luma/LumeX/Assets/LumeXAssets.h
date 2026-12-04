#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/LumeX/Core/LumeXTypes.h"
#include "Luma/Math/Math.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::LumeX {

struct BurstDesc {
    f32 timeSeconds = 0.0f;
    u32 count = 10;
    u32 repeatCount = 1;
    f32 repeatInterval = 1.0f;
};

struct LumeXEmitterAsset {
    u32 version = 1;
    std::string id = "Emitter_0";
    std::string name = "MainEmitter";
    bool enabled = true;
    SimulationTarget simTarget = SimulationTarget::CPU;
    SimulationSpace simSpace = SimulationSpace::World;
    u32 maxParticles = 4096;
    OverflowPolicy overflowPolicy = OverflowPolicy::DropSpawns;

    // Lifecycle & Spawning
    f32 duration = 5.0f;
    bool looping = true;
    f32 startDelay = 0.0f;
    f32 spawnRate = 25.0f;
    f32 spawnProbability = 1.0f;
    std::vector<BurstDesc> bursts;

    // Shape Location
    EmitterShape shape = EmitterShape::Point;
    Math::Vec3 shapeExtents{1.0f, 1.0f, 1.0f};
    f32 shapeRadius = 0.5f;
    f32 shapeInnerRadius = 0.0f;
    f32 coneAngleDeg = 25.0f;
    bool surfaceOnly = false;

    // Initialization
    f32 lifetimeMin = 1.0f;
    f32 lifetimeMax = 2.0f;
    Math::Vec3 velocityMin{-0.5f, 1.0f, -0.5f};
    Math::Vec3 velocityMax{0.5f, 3.0f, 0.5f};
    Math::Vec4 colorStart{1.0f, 1.0f, 1.0f, 1.0f};
    Math::Vec4 colorEnd{1.0f, 1.0f, 1.0f, 0.0f};
    Math::Vec2 spriteSizeMin{0.25f, 0.25f};
    Math::Vec2 spriteSizeMax{0.5f, 0.5f};

    // Forces & Motion
    Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    Math::Vec3 wind{0.0f, 0.0f, 0.0f};
    f32 drag = 0.1f;
    f32 curlNoiseAmplitude = 0.0f;
    f32 curlNoiseFrequency = 1.0f;
    f32 vortexStrength = 0.0f;
    f32 radialForceStrength = 0.0f;

    // Collision
    bool enablePlaneCollision = false;
    f32 collisionPlaneY = 0.0f;
    f32 collisionRestitution = 0.4f;
    f32 collisionFriction = 0.2f;
    bool killOnCollision = false;

    // Renderer
    RendererKind renderer = RendererKind::Sprite;
    std::string materialPath;
    std::string meshPath;
    u32 flipbookCols = 1;
    u32 flipbookRows = 1;
    f32 flipbookFps = 12.0f;
};

struct LumeXSystemAsset {
    u32 version = 1;
    std::string name = "LumeXSystem";
    f32 warmupTime = 0.0f;
    f32 fixedTimestep = 1.0f / 60.0f;
    u32 maxSubsteps = 4;
    bool deterministic = false;
    u32 randomSeed = 1337;
    std::vector<LumeXEmitterAsset> emitters;
    std::unordered_map<std::string, ParameterValue> userParameters;

    SerialValue Serialize() const;
    static bool Deserialize(const SerialValue& root, LumeXSystemAsset& out);

    // Built-in production templates
    static LumeXSystemAsset MakeTemplate(std::string_view templateName);
};

struct LumeXModuleAsset {
    u32 version = 1;
    std::string name = "CustomModule";
    ExecutionStage stage = ExecutionStage::ParticleUpdate;
    std::string expression;
};

struct LumeXFunctionAsset {
    u32 version = 1;
    std::string name = "CustomFunction";
    std::vector<std::string> inputs;
    std::vector<std::string> outputs;
};

struct LumeXParameterCollectionAsset {
    u32 version = 1;
    std::string name = "LumeXParameters";
    std::unordered_map<std::string, ParameterValue> parameters;
};

struct LumeXEffectTypeAsset {
    u32 version = 1;
    std::string name = "DefaultEffectType";
    f32 maxCullDistance = 150.0f;
    QualityLevel minQuality = QualityLevel::Low;
    bool allowPooling = true;
};

struct LumeXSimulationCacheAsset {
    u32 version = 1;
    std::string name = "SimulationCache";
    f32 sampleRateHz = 30.0f;
    u32 frameCount = 0;
};

struct LumeXVectorFieldAsset {
    u32 version = 1;
    std::string name = "VectorField";
    u32 dimX = 8, dimY = 8, dimZ = 8;
    Math::Vec3 boundsHalfExtents{5.0f, 5.0f, 5.0f};
    std::vector<Math::Vec3> vectors;
};

}  // namespace Luma::LumeX
