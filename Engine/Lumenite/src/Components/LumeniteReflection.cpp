#include "Luma/Lumenite/Components/LumeniteReflection.h"

#include "Luma/Scene/ComponentReflection.h"

namespace Luma {

template <>
const TypeInfo<Lumenite::LumeniteVolumeComponent>& GetTypeInfo<Lumenite::LumeniteVolumeComponent>() {
    static const TypeInfo<Lumenite::LumeniteVolumeComponent> info = [] {
        TypeBuilder<Lumenite::LumeniteVolumeComponent> b("LumeniteVolume");
        b.Property("enabled", &Lumenite::LumeniteVolumeComponent::enabled).Category("Volume");
        b.Property("infiniteExtent", &Lumenite::LumeniteVolumeComponent::infiniteExtent).Category("Volume");
        b.Property("halfExtents", &Lumenite::LumeniteVolumeComponent::halfExtents).Category("Volume");
        b.Property("priority", &Lumenite::LumeniteVolumeComponent::priority).Category("Volume");
        b.Property("blendRadius", &Lumenite::LumeniteVolumeComponent::blendRadius).Category("Volume").Range(0.0, 50.0);
        b.Property("indirectLightingIntensity", &Lumenite::LumeniteVolumeComponent::indirectLightingIntensity)
            .Category("Indirect Lighting").Range(0.0, 10.0);
        b.Property("indirectLightingDistance", &Lumenite::LumeniteVolumeComponent::indirectLightingDistance)
            .Category("Indirect Lighting").Range(1.0, 500.0);
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Lumenite::LumeniteProbeVolumeComponent>& GetTypeInfo<Lumenite::LumeniteProbeVolumeComponent>() {
    static const TypeInfo<Lumenite::LumeniteProbeVolumeComponent> info = [] {
        TypeBuilder<Lumenite::LumeniteProbeVolumeComponent> b("LumeniteProbeVolume");
        b.Property("enabled", &Lumenite::LumeniteProbeVolumeComponent::enabled).Category("Probe Grid");
        b.Property("halfExtents", &Lumenite::LumeniteProbeVolumeComponent::halfExtents).Category("Probe Grid");
        b.Property("probeSpacing", &Lumenite::LumeniteProbeVolumeComponent::probeSpacing)
            .Category("Probe Grid").Range(0.5, 25.0);
        b.Property("maxTraceDistance", &Lumenite::LumeniteProbeVolumeComponent::maxTraceDistance)
            .Category("Tracing").Range(1.0, 500.0);
        b.Property("updateBudget", &Lumenite::LumeniteProbeVolumeComponent::updateBudget)
            .Category("Budget").Range(1.0, 4096.0);
        b.Property("dynamicGeometryParticipation", &Lumenite::LumeniteProbeVolumeComponent::dynamicGeometryParticipation)
            .Category("Tracing");
        b.Property("emissiveContribution", &Lumenite::LumeniteProbeVolumeComponent::emissiveContribution)
            .Category("Tracing").Range(0.0, 10.0);
        b.Property("visualizeProbes", &Lumenite::LumeniteProbeVolumeComponent::visualizeProbes).Category("Debug");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Lumenite::LumeniteSettingsComponent>& GetTypeInfo<Lumenite::LumeniteSettingsComponent>() {
    static const TypeInfo<Lumenite::LumeniteSettingsComponent> info = [] {
        TypeBuilder<Lumenite::LumeniteSettingsComponent> b("LumeniteSettings");
        b.Property("giEnabled", &Lumenite::LumeniteSettingsComponent::giEnabled).Category("General");
        b.Property("reflectionsEnabled", &Lumenite::LumeniteSettingsComponent::reflectionsEnabled).Category("General");
        b.Property("quality", &Lumenite::LumeniteSettingsComponent::quality)
            .Category("General")
            .Enum({"Low", "Medium", "High", "Epic", "Cinematic"});
        b.Property("indirectLightingIntensity", &Lumenite::LumeniteSettingsComponent::indirectLightingIntensity)
            .Category("Indirect Lighting").Range(0.0, 10.0);
        b.Property("indirectLightingDistance", &Lumenite::LumeniteSettingsComponent::indirectLightingDistance)
            .Category("Indirect Lighting").Range(1.0, 500.0);
        b.Property("maxTraceDistance", &Lumenite::LumeniteSettingsComponent::maxTraceDistance)
            .Category("Tracing").Range(1.0, 500.0);
        b.Property("probeSpacing", &Lumenite::LumeniteSettingsComponent::probeSpacing)
            .Category("Tracing").Range(0.5, 25.0);
        b.Property("updateBudget", &Lumenite::LumeniteSettingsComponent::updateBudget)
            .Category("Tracing").Range(1.0, 4096.0);
        b.Property("emissiveContribution", &Lumenite::LumeniteSettingsComponent::emissiveContribution)
            .Category("Tracing").Range(0.0, 10.0);
        b.Property("dynamicGeometryParticipation", &Lumenite::LumeniteSettingsComponent::dynamicGeometryParticipation)
            .Category("Tracing");
        b.Property("temporalAccumulation", &Lumenite::LumeniteSettingsComponent::temporalAccumulation)
            .Category("Filtering");
        b.Property("historyRejection", &Lumenite::LumeniteSettingsComponent::historyRejection)
            .Category("Filtering").Range(0.0, 1.0);
        b.Property("spatialFiltering", &Lumenite::LumeniteSettingsComponent::spatialFiltering)
            .Category("Filtering");
        b.Property("giResolutionScale", &Lumenite::LumeniteSettingsComponent::giResolutionScale)
            .Category("Quality & Backend").Range(0.25, 1.0);
        b.Property("hardwareAccelerationMode", &Lumenite::LumeniteSettingsComponent::hardwareAccelerationMode)
            .Category("Quality & Backend")
            .Enum({"Auto", "SoftwareOnly", "HardwareRayTracing"});
        b.Property("debugMode", &Lumenite::LumeniteSettingsComponent::debugMode)
            .Category("Debug")
            .Enum({"None", "IndirectLightingOnly", "ProbeCoverage", "RadianceRepresentation",
                   "GIUpdateRegions", "TemporalHistory", "PerformanceMetrics"});
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Lumenite::LumeniteSceneCaptureComponent>& GetTypeInfo<Lumenite::LumeniteSceneCaptureComponent>() {
    static const TypeInfo<Lumenite::LumeniteSceneCaptureComponent> info = [] {
        TypeBuilder<Lumenite::LumeniteSceneCaptureComponent> b("LumeniteSceneCapture");
        b.Property("enabled", &Lumenite::LumeniteSceneCaptureComponent::enabled).Category("Capture");
        b.Property("captureRadius", &Lumenite::LumeniteSceneCaptureComponent::captureRadius)
            .Category("Capture").Range(1.0, 200.0);
        b.Property("refreshIntervalSeconds", &Lumenite::LumeniteSceneCaptureComponent::refreshIntervalSeconds)
            .Category("Capture").Range(0.0, 60.0);
        b.Property("captureEmissive", &Lumenite::LumeniteSceneCaptureComponent::captureEmissive).Category("Capture");
        b.Property("captureDynamicGeometry", &Lumenite::LumeniteSceneCaptureComponent::captureDynamicGeometry)
            .Category("Capture");
        return b.Build();
    }();
    return info;
}

template <>
const TypeInfo<Lumenite::LumeniteExclusionVolumeComponent>& GetTypeInfo<Lumenite::LumeniteExclusionVolumeComponent>() {
    static const TypeInfo<Lumenite::LumeniteExclusionVolumeComponent> info = [] {
        TypeBuilder<Lumenite::LumeniteExclusionVolumeComponent> b("LumeniteExclusionVolume");
        b.Property("active", &Lumenite::LumeniteExclusionVolumeComponent::active).Category("Exclusion");
        b.Property("halfExtents", &Lumenite::LumeniteExclusionVolumeComponent::halfExtents).Category("Exclusion");
        b.Property("excludeProbes", &Lumenite::LumeniteExclusionVolumeComponent::excludeProbes).Category("Exclusion");
        b.Property("excludeIndirectDiffuse", &Lumenite::LumeniteExclusionVolumeComponent::excludeIndirectDiffuse)
            .Category("Exclusion");
        return b.Build();
    }();
    return info;
}

}  // namespace Luma
