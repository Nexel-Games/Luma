#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/CRXSH/Water/GerstnerWaveField.hpp"
#include "Luma/Math/Math.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::Waterscape {

// Asset: WaterBodySettings (.lwbody)
struct WaterBodySettings {
    f32 waterLevel = 0.0f;
    f32 waterDepth = 20.0f;
    f32 density = 1000.0f;  // kg/m^3 (fresh=1000, ocean=1025)
    std::string surfaceMaterial;
    f32 shorelineFoamDistance = 1.5f;
    f32 shorelineBlendDistance = 2.0f;
    f32 shorelineDepthFade = 4.0f;

    SerialValue ToSerial() const;
    static bool FromSerial(const SerialValue& v, WaterBodySettings& out);
};

// Asset: WaterWaveAsset (.lwwave) — bridges directly to CRXSH::Water::GerstnerWaveField
struct WaterWaveAsset {
    f32 waveAmplitude = 0.35f;
    f32 waveFrequency = 0.25f;  // cycles/m -> wavelength = 1 / freq
    Math::Vec2 waveDirection{1.0f, 0.25f};
    f32 waveSpeed = 1.0f;
    f32 steepness = 0.5f;
    f32 surfaceTurbulence = 0.15f;

    CRXSH::Water::GerstnerFieldDesc ToGerstnerFieldDesc(f32 baseWaterHeight, f32 intensityScale = 1.0f) const;
    SerialValue ToSerial() const;
    static bool FromSerial(const SerialValue& v, WaterWaveAsset& out);
};

// Asset: WaterSurfaceProfile (.lwsurf)
struct WaterSurfaceProfile {
    Math::Vec3 absorption{0.25f, 0.08f, 0.03f};
    Math::Vec3 scattering{0.04f, 0.16f, 0.22f};
    f32 refractionIndex = 1.333f;
    f32 reflectionIntensity = 0.85f;
    f32 reflectionRoughness = 0.04f;
    Math::Vec3 underwaterFogColor{0.04f, 0.18f, 0.28f};
    f32 underwaterFogDensity = 0.035f;

    SerialValue ToSerial() const;
    static bool FromSerial(const SerialValue& v, WaterSurfaceProfile& out);
};

// Asset: WaterFlowProfile (.lwflow)
struct WaterFlowProfile {
    Math::Vec2 flowDirection{1.0f, 0.0f};
    f32 flowSpeed = 1.0f;
    f32 turbulenceScale = 0.1f;

    SerialValue ToSerial() const;
    static bool FromSerial(const SerialValue& v, WaterFlowProfile& out);
};

// Asset: BuoyancySettings (.lwbuoy)
struct BuoyancySettings {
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

    SerialValue ToSerial() const;
    static bool FromSerial(const SerialValue& v, BuoyancySettings& out);
};

}  // namespace Luma::Waterscape
