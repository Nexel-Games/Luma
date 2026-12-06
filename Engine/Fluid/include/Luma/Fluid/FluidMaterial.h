#pragma once

#include <string>

#include "Luma/Core/Types.h"
#include "Luma/Fluid/FluidTypes.h"
#include "Luma/Math/Math.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::Fluid {

// Reusable fluid material: physical properties drive the solver, visual
// properties drive the reconstructed surface shading. One solver serves water,
// lava, mud, oil, honey, liquid metal, etc. via material selection.
//
// NOTE: temperature-dependent viscosity, solidification, chemistry and
// multiphase behaviour are advanced features that require their own validated
// simulation models; they are not implied by these fields.
struct FluidMaterial {
    // --- Physical properties (solver-facing) ---
    f32 restDensity = 1000.0f;       // kg/m^3 (water 1000, oil ~900, honey ~1400)
    f32 viscosity = 0.02f;          // Resistance to flow [0..1]
    f32 surfaceTension = 0.0f;      // Cohesion / XSPH-like surface forces
    f32 vorticityStrength = 0.0f;   // Rotational motion enhancement
    f32 compressibility = 0.02f;    // Density-constraint compliance (relaxation)
    f32 gravityScale = 1.0f;        // Influence of gravity on this material
    f32 collisionFriction = 0.05f;
    f32 collisionRestitution = 0.0f;
    f32 temperature = 20.0f;        // Optional thermal input (C); not simulated.

    // --- Visual properties (rendering-facing) ---
    Math::Vec3 baseColor{0.06f, 0.28f, 0.36f};
    Math::Vec3 absorption{0.25f, 0.08f, 0.03f};  // Per-meter attenuation (rgb)
    Math::Vec3 scattering{0.04f, 0.16f, 0.22f};
    Math::Vec3 emissiveColor{0.0f, 0.0f, 0.0f};  // Lava / glowing liquids
    f32 absorptionDistance = 1.0f;
    f32 refractionIndex = 1.333f;   // Water 1.333, oil ~1.47, glass ~1.5
    f32 roughness = 0.04f;
    f32 scatteringIntensity = 0.65f;  // Light diffusion within the liquid
    f32 opacity = 1.0f;
    f32 foamThreshold = 0.4f;       // Curvature/velocity condition for foam
    Math::Vec3 foamColor{0.9f, 0.95f, 1.0f};
    f32 surfaceSmoothness = 1.0f;   // Reconstruction filtering strength

    std::string name = "Water";
    std::string id = "Water";       // Stable identifier referenced by assets.

    SerialValue ToSerial() const;
    static bool FromSerial(const SerialValue& v, FluidMaterial& out);
};

}  // namespace Luma::Fluid