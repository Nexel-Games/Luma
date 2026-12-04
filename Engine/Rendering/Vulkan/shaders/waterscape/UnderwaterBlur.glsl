// UnderwaterBlur.glsl - Stage 04: quality-tiered edge-controlled blur
// operating on distorted scene UV coordinates with optional depth-aware rejection.

#ifndef LUMA_WATERSCAPE_UNDERWATER_BLUR_GLSL
#define LUMA_WATERSCAPE_UNDERWATER_BLUR_GLSL

#include "UnderwaterParameters.glsl"

vec3 SampleUnderwaterSceneBlurred(vec2 uv, float centerLinearDepth, vec3 centerColor, float mask) {
    if (!UwHasFlag(kUwFlagBlur) || mask <= 1e-4) return centerColor;

    int quality = UwBlurQuality();
    float strength = UwBlurStrength() * mask;
    float radiusPx = UwBlurRadius();
    if (quality <= 0 || strength <= 1e-4 || radiusPx <= 1e-4) return centerColor;

    vec2 texel = lumaFrame.viewport.zw * radiusPx;
    vec3 accum = centerColor;
    float totalW = 1.0;

    if (quality == 1) {
        // 5-tap cross
        const vec2 offsets[4] = vec2[4](
            vec2( 1.0,  0.0), vec2(-1.0,  0.0),
            vec2( 0.0,  1.0), vec2( 0.0, -1.0)
        );
        for (int i = 0; i < 4; ++i) {
            vec2 suv = clamp(uv + offsets[i] * texel, vec2(0.001), vec2(0.999));
            accum += texture(lumaSceneTextures[kLumaPostProcessInput0], suv).rgb;
            totalW += 1.0;
        }
    } else if (quality == 2) {
        // 9-tap box/tent
        const vec2 offsets[8] = vec2[8](
            vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
            vec2( 0.707,  0.707), vec2(-0.707,  0.707),
            vec2( 0.707, -0.707), vec2(-0.707, -0.707)
        );
        for (int i = 0; i < 8; ++i) {
            vec2 suv = clamp(uv + offsets[i] * texel, vec2(0.001), vec2(0.999));
            accum += texture(lumaSceneTextures[kLumaPostProcessInput0], suv).rgb;
            totalW += 1.0;
        }
    } else {
        // Depth-aware 9-tap (rejects foreground/background depth discontinuities)
        const vec2 offsets[8] = vec2[8](
            vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
            vec2( 0.707,  0.707), vec2(-0.707,  0.707),
            vec2( 0.707, -0.707), vec2(-0.707, -0.707)
        );
        float threshold = UwBlurDepthThreshold();
        for (int i = 0; i < 8; ++i) {
            vec2 suv = clamp(uv + offsets[i] * texel, vec2(0.001), vec2(0.999));
            float sDev = texture(lumaSceneTextures[kLumaSceneDepth], suv).r;
            float sLin = LumaLinearDepth(suv, sDev);
            float w = exp(-abs(sLin - centerLinearDepth) / threshold);
            accum += texture(lumaSceneTextures[kLumaPostProcessInput0], suv).rgb * w;
            totalW += w;
        }
    }

    vec3 blurred = accum / max(totalW, 1e-4);
    return mix(centerColor, blurred, strength);
}

#endif  // LUMA_WATERSCAPE_UNDERWATER_BLUR_GLSL
