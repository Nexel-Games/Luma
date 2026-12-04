#pragma once

#include <string>

#include "Luma/Core/Types.h"

namespace Luma::Lumenite {

enum class LumeniteQuality : u8 {
    Low = 0,
    Medium = 1,
    High = 2,
    Epic = 3,
    Cinematic = 4,
};

enum class LumeniteBackend : u8 {
    Disabled = 0,
    ScreenSpaceGI = 1,
    SoftwareRadianceProbes = 2,
    HardwareRayTracing = 3,
};

enum class LumeniteHardwareMode : u8 {
    Auto = 0,
    SoftwareOnly = 1,
    HardwareRayTracing = 2,
};

enum class LumeniteDebugMode : u8 {
    None = 0,
    IndirectLightingOnly = 1,
    ProbeCoverage = 2,
    RadianceRepresentation = 3,
    GIUpdateRegions = 4,
    TemporalHistory = 5,
    PerformanceMetrics = 6,
};

struct LumeniteCapabilities {
    bool hardwareRayTracingSupported = false;
    bool computeShadersSupported = true;
    bool probeVolumesSupported = true;
    bool screenSpaceGISupported = true;
    std::string deviceName = "Software / Vulkan Compute";

    LumeniteBackend ResolveBackend(LumeniteHardwareMode mode, bool enabled, bool hasProbeVolume) const;
};

struct LumeniteDiagnostics {
    bool giEnabled = true;
    bool reflectionsEnabled = true;
    LumeniteQuality quality = LumeniteQuality::High;
    LumeniteBackend activeBackend = LumeniteBackend::SoftwareRadianceProbes;
    u32 totalProbes = 0;
    u32 activeProbes = 0;
    u32 dirtyProbesUpdatedThisFrame = 0;
    u32 pendingDirtyProbes = 0;
    u32 dirtyRegionsCount = 0;
    f32 cpuUpdateMs = 0.0f;
    f32 gpuPassMs = 0.0f;
    f32 memoryKB = 0.0f;
    u64 frameIndex = 0;
};

const char* ToString(LumeniteQuality q);
const char* ToString(LumeniteBackend b);
const char* ToString(LumeniteDebugMode d);

}  // namespace Luma::Lumenite
