#pragma once

#include "Luma/Core/Types.h"

// Quality and performance switches the deferred renderer reads every frame.
// Filled from the project's graphics settings (Luma::Graphics) by the host
// application; the renderer applies changes on the next RenderScene (shadow
// resources are rebuilt when their size changes).

namespace Luma::Renderer2 {

struct RenderQuality {
    bool shadows = true;
    u32 shadowMapSize = 2048;   // per cascade (power of two)
    u32 maxCascades = 4;        // [1, 4]
    f32 maxShadowDistance = 150.0f;
    bool fxaa = true;
    bool taa = false;  // temporal AA (main viewport); when on, fxaa is bypassed
    bool bloom = true;
    bool autoExposure = true;
    bool frustumCulling = true;
    bool shadowCasterCulling = true;
    // Mesh levels of detail: pick each instance's LOD by its screen size;
    // `lodBias` shifts the choice (positive = coarser, negative = finer).
    bool meshLods = true;
    i32 lodBias = 0;

    // --- Clustered lighting (froxel grid + LTC area lights) ---
    u32 clusterX = 16;            // froxel grid width  (screen tiles)
    u32 clusterY = 9;             // froxel grid height
    u32 clusterZ = 24;            // froxel depth slices
    u32 maxSceneLights = 4096;    // global dynamic light cap (SSBO size)
    u32 maxLightsPerCluster = 256;
    bool ltcAreaLights = true;    // LTC area shading (off => representative-point)

    bool operator==(const RenderQuality&) const = default;
};

}  // namespace Luma::Renderer2
