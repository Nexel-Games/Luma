#include "Luma/Lumenite/Core/LumeniteTypes.h"

namespace Luma::Lumenite {

LumeniteBackend LumeniteCapabilities::ResolveBackend(LumeniteHardwareMode mode, bool enabled,
                                                       bool hasProbeVolume) const {
    if (!enabled) return LumeniteBackend::Disabled;
    if (mode == LumeniteHardwareMode::HardwareRayTracing && hardwareRayTracingSupported) {
        return LumeniteBackend::HardwareRayTracing;
    }
    if (mode == LumeniteHardwareMode::Auto && hardwareRayTracingSupported) {
        return LumeniteBackend::HardwareRayTracing;
    }
    if (hasProbeVolume && probeVolumesSupported) {
        return LumeniteBackend::SoftwareRadianceProbes;
    }
    if (screenSpaceGISupported) {
        return LumeniteBackend::ScreenSpaceGI;
    }
    return LumeniteBackend::Disabled;
}

const char* ToString(LumeniteQuality q) {
    switch (q) {
        case LumeniteQuality::Low: return "Low";
        case LumeniteQuality::Medium: return "Medium";
        case LumeniteQuality::High: return "High";
        case LumeniteQuality::Epic: return "Epic";
        case LumeniteQuality::Cinematic: return "Cinematic";
    }
    return "High";
}

const char* ToString(LumeniteBackend b) {
    switch (b) {
        case LumeniteBackend::Disabled: return "Disabled";
        case LumeniteBackend::ScreenSpaceGI: return "SSGI";
        case LumeniteBackend::SoftwareRadianceProbes: return "SoftwareRadianceProbes";
        case LumeniteBackend::HardwareRayTracing: return "HardwareRayTracing";
    }
    return "SoftwareRadianceProbes";
}

const char* ToString(LumeniteDebugMode d) {
    switch (d) {
        case LumeniteDebugMode::None: return "None";
        case LumeniteDebugMode::IndirectLightingOnly: return "IndirectLightingOnly";
        case LumeniteDebugMode::ProbeCoverage: return "ProbeCoverage";
        case LumeniteDebugMode::RadianceRepresentation: return "RadianceRepresentation";
        case LumeniteDebugMode::GIUpdateRegions: return "GIUpdateRegions";
        case LumeniteDebugMode::TemporalHistory: return "TemporalHistory";
        case LumeniteDebugMode::PerformanceMetrics: return "PerformanceMetrics";
    }
    return "None";
}

}  // namespace Luma::Lumenite
