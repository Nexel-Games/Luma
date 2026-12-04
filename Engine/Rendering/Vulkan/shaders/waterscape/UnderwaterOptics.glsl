// UnderwaterOptics.glsl - Stages 05, 06, Caustics, and Waterline Coverage:
// linear depth fog, Beer-Lambert absorption, volume in-scattering,
// submerged world-space caustics, and per-pixel waterline coverage.

#ifndef LUMA_WATERSCAPE_OPTICS_GLSL
#define LUMA_WATERSCAPE_OPTICS_GLSL

#include "UnderwaterParameters.glsl"

// Per-pixel waterline mask: 1.0 below water surface, 0.0 above, smooth band at waterline.
float ComputeUnderwaterPixelMask(vec2 screenUV, float deviceDepth, vec3 worldPos) {
    float baseWeight = UwSubmersionWeight();
    if (!UwHasFlag(kUwFlagWaterline)) return baseWeight;

    // Reconstruct a point on the view ray in world space (near-plane ray when sky).
    vec3 rayPos = (deviceDepth <= 1e-5)
                      ? (lumaFrame.camPos.xyz + normalize(worldPos - lumaFrame.camPos.xyz) * 5.0)
                      : worldPos;
    float waterY = UwWaterSurfaceY();
    float thickness = UwWaterlineThickness();
    float pixelMask = 1.0 - smoothstep(waterY - thickness, waterY + thickness, rayPos.y);
    // When camera is well below the waterline, ensure full coverage.
    float camDepth = waterY - lumaFrame.camPos.y;
    float fullSub = smoothstep(thickness, thickness * 3.0, camDepth);
    return clamp(max(pixelMask, fullSub) * baseWeight, 0.0, 1.0);
}

// Projected dual-layer procedural caustics on submerged geometry (never on sky).
vec3 ComputeUnderwaterCaustics(vec3 worldPos, float deviceDepth, float waterDistance, float timeSec) {
    if (!UwHasFlag(kUwFlagCaustics) || deviceDepth <= 1e-5) return vec3(0.0);

    float scale = UwCausticsScale();
    float spd = UwCausticsSpeed();
    vec2 p1 = worldPos.xz * scale + vec2(timeSec * spd * 0.25, -timeSec * spd * 0.18);
    vec2 p2 = worldPos.xz * (scale * 1.43) + vec2(-timeSec * spd * 0.21, timeSec * spd * 0.29);

    float c1 = abs(sin(p1.x * 3.14159 + sin(p1.y * 2.7)) + cos(p1.y * 3.14159 + cos(p1.x * 2.3)));
    float c2 = abs(sin(p2.x * 3.14159 - cos(p2.y * 2.9)) + cos(p2.y * 3.14159 + sin(p2.x * 2.1)));
    float pattern = pow(clamp(1.0 - min(c1, c2) * 0.5, 0.0, 1.0), 4.0);

    // Attenuate caustics with distance from camera & depth under surface.
    float depthBelowSurface = max(UwWaterSurfaceY() - worldPos.y, 0.0);
    float fade = exp(-depthBelowSurface * 0.08) * exp(-waterDistance * 0.05);
    return UwScattering() * (pattern * UwCausticsIntensity() * fade * 2.0);
}

vec3 ApplyUnderwaterFogAndOptics(vec3 sceneColor, vec3 worldPos, float deviceDepth,
                                 float waterDistance, float timeSec) {
    vec3 color = sceneColor + ComputeUnderwaterCaustics(worldPos, deviceDepth, waterDistance, timeSec);

    // Beer-Lambert wavelength-dependent absorption: T(d) = exp(-sigma_a * density * d)
    vec3 sigmaA = UwAbsorption() * UwOpticalDensity();
    vec3 transmittance = exp(-sigmaA * max(waterDistance, 0.0));
    color *= transmittance;

    // In-scattering from water column
    vec3 inScatter = UwScattering() * (1.0 - transmittance) * UwScatteringIntensity();
    color += inScatter;

    // Distance-based depth fog: F = saturate((d - d_start) / (d_end - d_start)) ^ p
    if (UwHasFlag(kUwFlagDepthFog)) {
        float fogRange = max(UwFogEnd() - UwFogStart(), 0.0001);
        float fogMask = clamp((waterDistance - UwFogStart()) / fogRange, 0.0, 1.0);
        fogMask = pow(fogMask, UwFogFalloff());
        color = mix(color, UwFogColor(), fogMask);
    }

    return color;
}

#endif  // LUMA_WATERSCAPE_OPTICS_GLSL
