#pragma once

#include <string>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

struct FluidDomainComponent {
    bool enabled = true;
    u32 maxParticles = 8192;
    Math::Vec3 boundsHalfExtents{3.0f, 2.0f, 3.0f};
    f32 particleSpacing = 0.14f;
    f32 smoothingRadius = 0.28f;
    f32 particleRadius = 0.10f;
    Math::Vec3 initialFillHalfExtents{1.2f, 0.7f, 1.2f};
    bool initializeFilled = true;
    bool visible = true;
    Math::Vec3 debugColor{0.08f, 0.48f, 0.95f};
    std::string surfaceMaterial = "/Game/Materials/Waterscape/M_Waterscape_Water";
    u32 activeParticles = 0;
};

struct FluidEmitterComponent {
    bool enabled = true;
    f32 emissionRate = 120.0f;
    Math::Vec3 initialVelocity{0.0f, -0.5f, 0.0f};
    f32 radius = 0.25f;
};

}  // namespace Luma::Fluid
