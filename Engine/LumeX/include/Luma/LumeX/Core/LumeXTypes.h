#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <variant>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::LumeX {

enum class SimulationTarget : u8 { Auto = 0, CPU = 1, GPU = 2 };
enum class SimulationSpace : u8 { Local = 0, World = 1, Custom = 2 };
enum class InstanceState : u8 { Inactive = 0, Running = 1, Paused = 2, Completing = 3, Completed = 4, Failed = 5 };
enum class QualityLevel : u8 { Low = 0, Medium = 1, High = 2, Ultra = 3 };
enum class OverflowPolicy : u8 { DropSpawns = 0, RecycleOldest = 1 };
enum class DensityFalloff : u8 { Gaussian = 0, Smooth = 1, Linear = 2 };
enum class ShadowQuality : u8 { Off = 0, Low = 1, Medium = 2, High = 3 };

enum class ExecutionStage : u8 {
    SystemSpawn = 0,
    SystemUpdate = 1,
    EmitterSpawn = 2,
    EmitterUpdate = 3,
    ParticleSpawn = 4,
    ParticleUpdate = 5,
    EventHandler = 6,
    SimulationStage = 7,
    Render = 8,
};

enum class EmitterShape : u8 {
    Point = 0,
    Line = 1,
    Circle = 2,
    Ring = 3,
    Disc = 4,
    Box = 5,
    Sphere = 6,
    Hemisphere = 7,
    Cone = 8,
    Cylinder = 9,
    Capsule = 10,
    Torus = 11,
};

enum class RendererKind : u8 {
    Sprite = 0,
    Mesh = 1,
    Ribbon = 2,
    Trail = 3,
    Beam = 4,
    Flipbook = 5,
    Decal = 6,
    Light = 7,
    Volumetric = 8,
};

// How a sprite particle is shaded. Unlit = colour x texture (fire, sparks,
// glows). Lit = sun + sky lighting through the sprite's normal map (or a
// rounded billboard normal) with back-lit translucency (smoke, dust, debris).
enum class SpriteLighting : u8 {
    Unlit = 0,
    Lit = 1,
};

// How a sprite combines with what is behind it. Alpha = covers (smoke, dust).
// Additive = adds light, overlaps build a hot core (fire, sparks, glows).
enum class SpriteBlend : u8 {
    Alpha = 0,
    Additive = 1,
};

enum class LumeXEventType : u8 {
    SystemStarted = 0,
    SystemCompleted = 1,
    EmitterStarted = 2,
    EmitterCompleted = 3,
    ParticleSpawned = 4,
    ParticleDeath = 5,
    ParticleCollision = 6,
    CapacityReached = 7,
    SimulationError = 8,
    Custom = 9,
};

struct InstanceHandle {
    u32 index = UINT32_MAX;
    u32 generation = 0;

    bool IsValid() const { return index != UINT32_MAX; }
    bool operator==(const InstanceHandle&) const = default;
};

using ParameterValue = std::variant<f32, i32, bool, Math::Vec2, Math::Vec3, Math::Vec4, std::string>;

struct LumeXEvent {
    LumeXEventType type = LumeXEventType::Custom;
    std::string name;
    u32 emitterIndex = 0;
    u32 particleIndex = 0;
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
    Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
    f32 scalarPayload = 0.0f;
};

struct LumeXStatistics {
    u32 activeEmitters = 0;
    u32 activeParticles = 0;
    u32 allocatedParticleCapacity = 0;
    u32 droppedSpawns = 0;
    u32 droppedEvents = 0;
    u64 gpuMemoryBytes = 0;
    u64 cpuMemoryBytes = 0;
    f32 cpuTimeMs = 0.0f;
    f32 gpuSimulationTimeMs = 0.0f;
    f32 gpuRenderTimeMs = 0.0f;
    f32 volumetricGpuTimeMs = 0.0f;
    u32 volumetricParticles = 0;
    u32 meshParticles = 0;
    u32 volumetricVoxels = 0;
    u64 sampleTick = 0;
    bool statsFromPreviousGpuTick = false;
};

}  // namespace Luma::LumeX
