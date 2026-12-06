// WaterscapeSurface.glsl - Simulation-driven micro-ripples, crest whitecaps,
// and shoreline foam aligned with Waterscape velocity and wave steepness.

#ifndef LUMA_WATERSCAPE_SURFACE_GLSL
#define LUMA_WATERSCAPE_SURFACE_GLSL

#include "WaterscapeCommon.glsl"

// Procedural multi-octave capillary ripple normal in tangent space, advected
// along flowDirection * flowSpeed and scaled by surfaceTurbulence.
vec3 WaterscapeMicroRippleNormal(vec2 worldXZ, vec2 flowDir, float flowSpeed,
                                 float turbulence, float timeSec) {
    if (turbulence <= 1e-4) return vec3(0.0, 0.0, 1.0);

    vec2 uv1 = WaterscapeFlowUV(worldXZ, flowDir, flowSpeed, timeSec, 1.35);
    vec2 uv2 = WaterscapeFlowUV(worldXZ, vec2(-flowDir.y, flowDir.x) * 0.4 + flowDir * 0.9,
                                flowSpeed * 1.3, timeSec, 2.75);

    float h1x = cos(uv1.x * 6.28318 + sin(uv1.y * 4.1)) * 0.5;
    float h1z = sin(uv1.y * 6.28318 + cos(uv1.x * 3.7)) * 0.5;
    float h2x = cos(uv2.x * 9.42477 - uv2.y * 5.2) * 0.35;
    float h2z = sin(uv2.y * 9.42477 + uv2.x * 4.8) * 0.35;

    float strength = turbulence * 0.22;
    vec3 n = vec3(-(h1x + h2x) * strength, -(h1z + h2z) * strength, 1.0);
    return normalize(n);
}

// Crest foam factor driven by wave normal slope (steepness) and turbulence.
float WaterscapeCrestFoam(vec3 worldNormal, vec2 worldXZ, vec2 flowDir, float flowSpeed,
                          float turbulence, float timeSec) {
    float slope = 1.0 - clamp(worldNormal.y, 0.0, 1.0);
    vec2 uv = WaterscapeFlowUV(worldXZ, flowDir, flowSpeed, timeSec, 0.65);
    float pattern = 0.5 + 0.5 * sin(uv.x * 5.5 + cos(uv.y * 4.3));
    float raw = smoothstep(0.08, 0.28, slope + turbulence * 0.08);
    return clamp(raw * mix(0.5, 1.0, pattern), 0.0, 1.0);
}

// Shoreline foam factor driven by vertical water depth vs shorelineFoamDistance.
float WaterscapeShorelineFoam(float verticalDepth, float shoreFoamDist,
                              vec2 worldXZ, vec2 flowDir, float flowSpeed, float timeSec) {
    if (shoreFoamDist <= 1e-4) return 0.0;
    float edge = 1.0 - smoothstep(0.0, shoreFoamDist, verticalDepth);
    vec2 uv = WaterscapeFlowUV(worldXZ, flowDir, flowSpeed, timeSec, 1.8);
    float breakup = 0.55 + 0.45 * sin(uv.x * 7.0 + uv.y * 6.0);
    return clamp(edge * breakup, 0.0, 1.0);
}

#endif  // LUMA_WATERSCAPE_SURFACE_GLSL
