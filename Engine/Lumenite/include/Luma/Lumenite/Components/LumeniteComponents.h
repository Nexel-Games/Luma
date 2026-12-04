#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Lumenite/Core/LumeniteTypes.h"
#include "Luma/Math/Math.h"

namespace Luma::Lumenite {

struct LumeniteVolumeComponent {
    bool enabled = true;
    bool infiniteExtent = false;
    Math::Vec3 halfExtents{25.0f, 15.0f, 25.0f};
    i32 priority = 0;
    f32 blendRadius = 2.0f;
    f32 indirectLightingIntensity = 1.0f;
    f32 indirectLightingDistance = 40.0f;
};

struct LumeniteProbeVolumeComponent {
    bool enabled = true;
    Math::Vec3 halfExtents{20.0f, 10.0f, 20.0f};
    f32 probeSpacing = 2.5f;
    f32 maxTraceDistance = 30.0f;
    u32 updateBudget = 64;
    bool dynamicGeometryParticipation = true;
    f32 emissiveContribution = 1.0f;
    bool visualizeProbes = false;
};

struct LumeniteSettingsComponent {
    bool giEnabled = true;
    bool reflectionsEnabled = true;
    LumeniteQuality quality = LumeniteQuality::High;
    f32 indirectLightingIntensity = 1.0f;
    f32 indirectLightingDistance = 40.0f;
    f32 maxTraceDistance = 30.0f;
    f32 probeSpacing = 2.5f;
    u32 updateBudget = 64;
    bool temporalAccumulation = true;
    f32 historyRejection = 0.25f;
    bool spatialFiltering = true;
    f32 emissiveContribution = 1.0f;
    bool dynamicGeometryParticipation = true;
    LumeniteDebugMode debugMode = LumeniteDebugMode::None;
    f32 giResolutionScale = 0.5f;
    LumeniteHardwareMode hardwareAccelerationMode = LumeniteHardwareMode::Auto;
};

struct LumeniteSceneCaptureComponent {
    bool enabled = true;
    f32 captureRadius = 20.0f;
    f32 refreshIntervalSeconds = 0.0f;
    bool captureEmissive = true;
    bool captureDynamicGeometry = true;
};

struct LumeniteExclusionVolumeComponent {
    bool active = true;
    Math::Vec3 halfExtents{10.0f, 10.0f, 10.0f};
    bool excludeProbes = true;
    bool excludeIndirectDiffuse = true;
};

}  // namespace Luma::Lumenite
