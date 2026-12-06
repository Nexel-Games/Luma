#pragma once

#include "Luma/Core/Types.h"
#include "Luma/LumeX/Core/LumeXTypes.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::LumeX {

struct LumeXProjectSettings {
    // General
    bool enableLumeX = true;
    SimulationTarget defaultSimulationTarget = SimulationTarget::Auto;
    bool enableComponentPooling = true;
    bool allowCpuFallback = true;

    // Simulation
    f32 defaultSimulationFrequencyHz = 60.0f;
    u32 maxSubsteps = 4;
    f32 maxCatchUpMs = 100.0f;
    u32 maxCpuParticles = 100000;
    u32 maxGpuParticles = 1000000;
    u32 maxActiveSystems = 512;
    u32 maxEmittersPerSystem = 64;
    u32 maxParticlesPerEmitter = 262144;
    bool deterministicCpuSimulation = false;

    // GPU Resources
    u32 gpuParticleMemoryBudgetMB = 256;
    u32 cpuParticleMemoryBudgetMB = 128;
    u32 gpuEventBufferBudgetMB = 16;
    u32 gpuReadbackBudgetKB = 256;
    u32 particlePoolInitialCapacity = 65536;
    bool enableGpuCompaction = true;
    bool enableIndirectDispatch = true;
    bool enableIndirectRendering = true;
    bool enableGpuSorting = true;

    // Rendering
    bool enableSoftParticles = true;
    bool enableParticleDistortion = true;
    bool enableLitParticles = true;
    bool enableParticleShadows = true;
    bool enableParticleLights = true;
    u32 maxParticleLights = 32;
    bool enableVolumetricEffects = true;

    // Volumetric Budgets
    u32 volumetricMemoryBudgetMB = 64;
    f32 volumetricGpuBudgetMs = 2.0f;
    u32 volumetricMaxResolution = 96;
    f32 volumetricResolutionScale = 0.5f;
    bool enableVolumetricTemporal = true;
    f32 volumetricLodDistance = 60.0f;

    // Events
    u32 maxEventsPerFrame = 65536;
    u32 maxGpuToCpuEventsPerFrame = 1024;
    u32 maxEventChainDepth = 4;

    // Scalability
    QualityLevel scalabilityTier = QualityLevel::High;
    f32 gpuFrameBudgetMs = 4.0f;
    f32 spawnRateScale = 1.0f;
    bool distanceCullingEnabled = true;

    void Sanitize();
    SerialValue Serialize() const;
    static LumeXProjectSettings Deserialize(const SerialValue& root);
    static LumeXProjectSettings& Global();
};

}  // namespace Luma::LumeX
