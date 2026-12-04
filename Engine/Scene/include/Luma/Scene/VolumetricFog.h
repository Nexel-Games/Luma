#pragma once

#include "Luma/Scene/ComponentReflection.h"

namespace Luma {

struct VolumetricFogComponent {
    bool enabled = true;
    f32 density = 0.025f;
    f32 heightFalloff = 0.08f;
    Math::Vec3 scatteringColor{0.9f, 0.94f, 1.0f};
    f32 anisotropy = 0.35f;
    f32 maxDistance = 150.0f;
    u32 steps = 24;
};

template <>
const TypeInfo<VolumetricFogComponent>& GetTypeInfo<VolumetricFogComponent>();

}  // namespace Luma
