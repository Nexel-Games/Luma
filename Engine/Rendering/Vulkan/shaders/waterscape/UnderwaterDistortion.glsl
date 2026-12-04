// UnderwaterDistortion.glsl - Stages 01 & 02: multi-frequency screen-space
// ripple warping and optional center-based lens distortion with edge preservation.

#ifndef LUMA_WATERSCAPE_UNDERWATER_DISTORTION_GLSL
#define LUMA_WATERSCAPE_UNDERWATER_DISTORTION_GLSL

#include "UnderwaterParameters.glsl"

vec2 ApplyUnderwaterRippleWarping(vec2 uv, float timeSec, float mask) {
    if (!UwHasFlag(kUwFlagRipple) || mask <= 1e-4) return uv;

    float f1 = UwRippleFreq();
    float s1 = UwRippleStrength();
    float f2 = UwRippleFreq2();
    float s2 = UwRippleStrength2();
    float spd = UwRippleSpeed();

    vec2 r1 = vec2(sin(uv.y * f1 + timeSec * spd),
                   cos(uv.x * f1 - timeSec * spd));
    vec2 r2 = vec2(sin((uv.x + uv.y) * f2 - timeSec * spd * 1.35),
                   cos((uv.x - uv.y) * f2 + timeSec * spd * 1.15));

    // Fade distortion smoothly near screen edges to prevent out-of-bounds tearing.
    vec2 edgeDist = min(uv, 1.0 - uv);
    float edgeFade = smoothstep(0.0, 0.06, min(edgeDist.x, edgeDist.y));
    vec2 offset = (r1 * s1 + r2 * s2) * edgeFade * mask;
    return clamp(uv + offset, vec2(0.001), vec2(0.999));
}

vec2 ApplyUnderwaterLensDistortion(vec2 uv, float mask) {
    if (!UwHasFlag(kUwFlagLens) || mask <= 1e-4) return uv;

    vec2 centered = uv - vec2(0.5);
    float aspect = lumaFrame.viewport.x * lumaFrame.viewport.w;
    vec2 aspectCentered = vec2(centered.x * aspect, centered.y);
    float maxR = length(vec2(0.5 * aspect, 0.5));
    float normDist = clamp(length(aspectCentered) / max(maxR, 1e-4), 0.0, 1.0);

    // Center-based scaling with radial edge preservation.
    float radialMask = pow(1.0 - normDist, UwEdgeFalloff()) * UwLensStrength() * mask;
    vec2 scaled = centered * UwLensScale() + vec2(0.5);
    return clamp(mix(uv, scaled, radialMask), vec2(0.001), vec2(0.999));
}

#endif  // LUMA_WATERSCAPE_UNDERWATER_DISTORTION_GLSL
