#version 450
#extension GL_GOOGLE_include_directive : require
#include "OceanCommon.glsl"

// Camera-centred polar grid (VulkanOcean::BuildGrid): cells grow with distance
// so screen-space density stays roughly constant out to the horizon. Each
// vertex samples the displacement of the three cascades at its world
// position, with a mip matching its cell size so far waves average instead
// of aliasing.
layout(location = 0) in vec2 inOffset;  // metres from the grid centre

layout(set = 0, binding = 0) uniform sampler2DArray uDisplacement;

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec2 vSurfaceXZ;  // undisplaced (texture) position
layout(location = 2) out float vHeight;    // wave height above the still level

void main() {
    vec2 xz = ocean.gridCentre.xy + inOffset;
    // Approximate cell size here (the grid grows ~1.6% per ring).
    float cell = max(0.15, length(inOffset) * 0.0164);
    vec3 displaced = vec3(0.0);
    for (int c = 0; c < kOceanCascades; ++c) {
        float L = ocean.lengths[c];
        float texel = L / float(kOceanN);
        float lod = max(0.0, log2(cell / texel));
        displaced += textureLod(uDisplacement, vec3(xz / L, float(c)), lod).xyz;
    }
    // Fade displacement on the last rings so the skirt meets the horizon flat.
    float fade = 1.0 - smoothstep(0.6, 1.0, length(inOffset) / ocean.gridCentre.w);
    displaced *= fade;
    vec3 world = vec3(xz.x, ocean.gridCentre.z, xz.y) + displaced;
    vWorldPos = world;
    vSurfaceXZ = xz;
    vHeight = displaced.y;
    gl_Position = ocean.viewProj * vec4(world, 1.0);
}
