#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Waterscape/Assets/WaterAssets.h"

namespace Luma::Waterscape {

enum class WaterBodyKind : u8 {
    Ocean = 0,
    Lake,
    River,
    Pond,
    Custom,
    Volume,
};

// How this body's water is simulated. Mirrors Fluid::FluidSimulationMode so the
// Waterscape component, the Fluid particle service, and the editor UI share one
// vocabulary (see Engine/Fluid/.../FluidTypes.h).
//   Surface       — analytic Gerstner swell + live shallow-water ripple field
//                   (fast; the default; the visible surface is a displaced mesh).
//   ParticleFluid — the surface mesh is suppressed and the visible water comes
//                   from the simulated particle fluid (volumetric splashes/pour).
//   Hybrid        — surface mesh for the bulk volume plus localized particle
//                   simulation for strong physical interactions.
enum class WaterSimulationMode : u8 {
    Surface = 0,
    ParticleFluid = 1,
    Hybrid = 2,
};

struct WaterBodyComponent {
    WaterBodyKind kind = WaterBodyKind::Lake;
    WaterSimulationMode simulationMode = WaterSimulationMode::Surface;
    bool infiniteExtent = false;
    Math::Vec3 boundsHalfExtents{50.0f, 10.0f, 50.0f};

    // Core water properties
    f32 waterLevel = 0.0f;
    f32 waterDepth = 20.0f;
    f32 density = 1000.0f;
    std::string surfaceMaterial;

    // Flow
    Math::Vec2 flowDirection{1.0f, 0.0f};
    f32 flowSpeed = 1.0f;

    // Waves
    f32 waveAmplitude = 0.35f;
    f32 waveFrequency = 0.25f;
    Math::Vec2 waveDirection{1.0f, 0.25f};
    f32 waveSpeed = 1.0f;
    f32 waveIntensity = 1.0f;
    f32 surfaceTurbulence = 0.15f;

    // Shoreline
    f32 shorelineFoamDistance = 1.5f;
    f32 shorelineBlendDistance = 2.0f;

    // Underwater & optical
    Math::Vec3 underwaterFogColor{0.04f, 0.18f, 0.28f};
    f32 underwaterFogDensity = 0.035f;
    Math::Vec3 absorption{0.25f, 0.08f, 0.03f};
    Math::Vec3 scattering{0.04f, 0.16f, 0.22f};
    f32 refractionIndex = 1.333f;
    f32 reflectionIntensity = 0.85f;
    f32 reflectionRoughness = 0.04f;
};

struct WaterSurfaceComponent {
    u32 meshResolutionX = 64;
    u32 meshResolutionZ = 64;
    bool enableGerstnerWaves = true;
    f32 surfaceTurbulence = 0.15f;
    f32 shorelineFoamWidth = 1.5f;
    f32 refractionScale = 1.0f;
    f32 reflectionScale = 1.0f;
};

struct WaterSplineComponent {
    std::vector<Math::Vec3> controlPoints{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 50.0f}};
    f32 riverWidth = 12.0f;
    f32 riverDepth = 5.0f;
    f32 flowSpeed = 2.5f;
};

struct BuoyancyComponent {
    bool enabled = true;
    bool useObjectMass = true;
    f32 fluidDensity = 1000.0f;
    f32 buoyancyMultiplier = 1.0f;
    f32 linearWaterDrag = 1.5f;
    f32 angularWaterDrag = 1.2f;
    std::vector<Math::Vec3> pontoonPositions{{0.0f, 0.0f, 0.0f}};
    std::vector<f32> pontoonRadii{0.5f};
    f32 maxBuoyancyForce = 50000.0f;
    bool waveFollowing = true;
    f32 currentInfluence = 1.0f;
    f32 submersionThreshold = 0.02f;

    // Runtime telemetry (updated by WaterscapeSystem)
    f32 submergedFraction = 0.0f;
    bool isSubmerged = false;
    Math::Vec3 lastBuoyancyForce{0.0f, 0.0f, 0.0f};
};

struct WaterInteractionComponent {
    bool enabled = true;
    f32 wakeStrength = 1.0f;
    f32 rippleRadius = 1.5f;
    f32 minVelocityThreshold = 0.25f;
};

struct WaterFlowComponent {
    Math::Vec2 flowDirection{1.0f, 0.0f};
    f32 flowSpeed = 1.0f;
    f32 turbulence = 0.1f;
};

struct SwimmingComponent {
    bool isSwimming = false;
    f32 swimSpeed = 4.5f;
    f32 verticalSwimSpeed = 3.0f;
    f32 neutralBuoyancyDepth = 0.8f;
    f32 submersionDepth = 0.0f;
};

enum class UnderwaterBlurQuality : u8 {
    Disabled = 0,
    FiveTap = 1,
    NineTap = 2,
    DepthAware = 3
};

struct UnderwaterEffectsComponent {
    // General Underwater Settings
    bool enabled = true;
    bool isUnderwater = false;
    f32 blendRadius = 1.0f;
    f32 transitionHysteresis = 0.05f;
    f32 refractionDistortion = 0.02f;

    // Depth Fog
    bool enableDepthFog = true;
    Math::Vec3 fogColor{0.04f, 0.18f, 0.28f};
    f32 fogStartDistance = 2.0f;
    f32 fogEndDistance = 7.0f;
    f32 fogFalloff = 0.5f;
    f32 fogDensity = 0.035f;

    // Absorption and Scattering
    Math::Vec3 absorption{0.25f, 0.08f, 0.03f};
    Math::Vec3 scattering{0.04f, 0.16f, 0.22f};
    f32 opticalDensity = 1.0f;
    f32 scatteringIntensity = 0.65f;

    // Ripple Warping
    bool enableRippleWarping = true;
    f32 rippleStrength = 0.003f;
    f32 rippleFrequency = 35.0f;
    f32 rippleSpeed = 0.8f;
    f32 secondaryRippleStrength = 0.0015f;
    f32 secondaryRippleFrequency = 57.0f;

    // Lens Distortion
    bool enableLensDistortion = false;
    f32 lensScale = 0.70f;
    f32 lensStrength = 0.15f;
    f32 edgeFalloff = 2.0f;

    // Blur
    bool enableEdgeBlur = true;
    UnderwaterBlurQuality blurQuality = UnderwaterBlurQuality::NineTap;
    f32 blurStrength = 0.25f;
    f32 blurRadius = 2.0f;
    f32 blurDepthThreshold = 1.5f;

    // Caustics
    bool enableCaustics = true;
    f32 causticsIntensity = 0.45f;
    f32 causticsScale = 0.35f;
    f32 causticsSpeed = 0.6f;

    // Waterline Transition
    bool enableWaterline = true;
    f32 waterlineThickness = 0.08f;
};

struct WaterExclusionVolumeComponent {
    bool active = true;
    Math::Vec3 halfExtents{10.0f, 10.0f, 10.0f};
};

}  // namespace Luma::Waterscape
