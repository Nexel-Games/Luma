#pragma once

#include <unordered_map>
#include <vector>

#include "Luma/Lumenite/Components/LumeniteComponents.h"
#include "Luma/Lumenite/Core/LumeniteTypes.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSystems.h"

namespace Luma::Lumenite {

struct LumeniteSurfaceOverride {
    Math::Vec3 albedo{0.75f, 0.75f, 0.75f};
    Math::Vec3 emissive{0.0f, 0.0f, 0.0f};
    Math::Vec3 localHalfExtents{0.5f, 0.5f, 0.5f};
    bool hasCustomHalfExtents = false;
};

struct LumeniteRenderData {
    bool enabled = true;
    LumeniteQuality quality = LumeniteQuality::High;
    LumeniteBackend backend = LumeniteBackend::SoftwareRadianceProbes;
    LumeniteDebugMode debugMode = LumeniteDebugMode::None;

    f32 indirectIntensity = 1.0f;
    f32 indirectDistance = 40.0f;
    f32 maxTraceDistance = 30.0f;
    f32 emissiveContribution = 1.0f;
    f32 resolutionScale = 0.5f;
    bool temporalAccumulation = true;
    f32 historyRejection = 0.25f;
    bool spatialFiltering = true;

    Math::Vec3 probeOrigin{0.0f, 0.0f, 0.0f};
    f32 probeSpacing = 2.5f;
    u32 probeDimX = 0;
    u32 probeDimY = 0;
    u32 probeDimZ = 0;
    // RGB = average irradiance, A = validity / temporal weight (0 = excluded/invalid, 1 = valid)
    std::vector<Math::Vec4> probeIrradiance;
};

// Native dynamic Global Illumination system for Luma Engine.
// Manages radiance probe grids, incremental dirty-region updates, multi-bounce
// diffuse & color bleeding, emissive contribution, temporal accumulation,
// spatial filtering, hardware capability detection, and debug diagnostics.
class LumeniteSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.Lumenite"; }

    void OnPlayBegin(Scene& scene) override;
    void OnPlayEnd(Scene& scene) override;
    void FixedUpdate(Scene& scene, f64 seconds) override;
    void Update(Scene& scene, f64 seconds) override;

    // Steps GI for authoring or runtime scenes (rebuilds/updates dirty probes
    // up to updateBudget and tracks geometry/light changes).
    void StepScene(const Scene& scene, f64 dt);
    static void SetViewPosition(const Scene& scene, Math::Vec3 position);

    // --- Native GI API ---
    static LumeniteCapabilities QueryCapabilities();
    static void SetHardwareRayTracingSupported(bool supported, std::string deviceName = {});

    static bool SetGIEnabled(Scene& scene, bool enabled);
    static bool IsGIEnabled(const Scene& scene);
    static bool SetReflectionsEnabled(Scene& scene, bool enabled);
    static bool IsReflectionsEnabled(const Scene& scene);
    static bool SetQuality(Scene& scene, LumeniteQuality quality);
    static LumeniteQuality GetQuality(const Scene& scene);
    static bool SetIndirectLightingIntensity(Scene& scene, f32 intensity);
    static bool SetDebugMode(Scene& scene, LumeniteDebugMode mode);

    static void InvalidateRegion(Scene& scene, const Math::Vec3& minBounds, const Math::Vec3& maxBounds);
    static void InvalidateAll(Scene& scene);
    static bool RequestRefresh(Scene& scene, f32 budgetHint = 1.0f);

    static void SetSurfaceAppearance(Scene& scene, Entity entity, const LumeniteSurfaceOverride& surface);
    static LumeniteDiagnostics GetDiagnostics(const Scene& scene);

    // Samples trilinearly interpolated indirect irradiance at `worldPos` along `normal`.
    static Math::Vec3 SampleIrradiance(const Scene& scene, const Math::Vec3& worldPos,
                                       const Math::Vec3& normal = {0.0f, 1.0f, 0.0f});

    // Exports GPU-ready probe grid & GI parameters for SceneView / VulkanDeferredRenderer.
    static void BuildRenderData(const Scene& scene, LumeniteRenderData& out);

    // Effective settings resolved from LumeniteSettingsComponent / LumeniteVolumeComponent.
    static LumeniteSettingsComponent ResolveSettings(const Scene& scene);

private:
    struct Probe {
        Math::Vec3 position{0.0f, 0.0f, 0.0f};
        Math::Vec3 irradiance{0.0f, 0.0f, 0.0f};
        Math::Vec3 history{0.0f, 0.0f, 0.0f};
        Math::Vec3 directionalBias{0.0f, 1.0f, 0.0f};
        bool valid = true;
        bool dirty = true;
        u64 lastUpdatedFrame = 0;
    };

    struct DirtyBox {
        Math::Vec3 minB{0.0f, 0.0f, 0.0f};
        Math::Vec3 maxB{0.0f, 0.0f, 0.0f};
    };

    struct SceneState {
        bool initialized = false;
        Math::Vec3 viewPosition{};
        u64 bakeSettingsHash = 0;
        Math::Vec3 origin{0.0f, 0.0f, 0.0f};
        f32 spacing = 2.5f;
        u32 dimX = 0;
        u32 dimY = 0;
        u32 dimZ = 0;
        std::vector<Probe> probes;
        std::vector<DirtyBox> dirtyRegions;
        std::unordered_map<u32, u64> entityHashes;
        std::unordered_map<u32, LumeniteSurfaceOverride> surfaceOverrides;
        f32 budgetMultiplier = 1.0f;
        u64 frameIndex = 0;
        LumeniteDiagnostics diagnostics;
    };

    static SceneState& StateFor(const Scene& scene);
    static void EnsureProbeGrid(const Scene& scene, SceneState& state, const LumeniteSettingsComponent& settings);
    static void DetectSceneChanges(const Scene& scene, SceneState& state, const LumeniteSettingsComponent& settings);
    static void UpdateDirtyProbes(const Scene& scene, SceneState& state, const LumeniteSettingsComponent& settings);
};

LumeniteSystem* ActiveLumeniteSystem(Scene& scene);
[[nodiscard]] RegistrationToken RegisterLumeniteSystem(SceneSystemRegistry& registry);

}  // namespace Luma::Lumenite
