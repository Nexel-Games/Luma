#ifndef LUMA_OCEAN_COMMON_GLSL
#define LUMA_OCEAN_COMMON_GLSL

// GPU spectral ocean (Tessendorf 2001, "Simulating Ocean Water"): four FFT
// cascades of N x N, each tiling a square patch of side length lengths[c].
// Run by Vulkan/Ocean/VulkanOcean.cpp.
const int kOceanN = 256;
const int kOceanCascades = 4;
const int kOceanMaxInteractors = 16;

// Per-frame constants (std140, VulkanOcean.cpp OceanFrameGpu).
layout(std140, set = 0, binding = 2) uniform OceanFrame {
    mat4 viewProj;
    mat4 invViewProj;
    vec4 camPos;       // xyz camera, w time (s)
    vec4 lengths;      // cascade patch sizes (m)
    vec4 params;       // x choppiness, y foam amount, z -, w reflection intensity
    vec4 gridCentre;   // xy snapped grid centre (world xz), z water level, w max grid radius
    vec4 foam;         // rgb foam colour, w breakup noise scale
    vec4 shading;      // x sun glitter, y subsurface, z normal strength, w horizon haze distance (m)
    // Water material (shared with the particle fluid's water optics).
    vec4 shallowColor;         // rgb colour, a opacity
    vec4 deepColor;            // rgb colour, a opacity
    vec4 absorptionIOR;        // rgb absorption (1/m), a index of refraction
    vec4 scatteringRoughness;  // rgb -, a roughness
    vec4 misc;                 // x depth fade (m), y specular, z grazing opacity, w refraction scale
    vec4 contact;              // x contact foam width (m), y strength, z interactor count
    // Floating bodies: [2i] xyz centre, w horizontal radius; [2i+1] xyz velocity, w immersion.
    vec4 interactors[kOceanMaxInteractors * 3];  // positionRadius, velocityImmersion, params
} ocean;

#endif
