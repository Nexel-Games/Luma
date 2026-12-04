// WaterscapeUnderwater.glsl - Native Waterscape Underwater Post-Process Shader.
// Assembles Stages 01..07 cleanly inside Luma's material_postprocess.frag pass
// (BeforeTonemapping HDR linear space).

#ifndef LUMA_WATERSCAPE_UNDERWATER_GLSL
#define LUMA_WATERSCAPE_UNDERWATER_GLSL

#include "UnderwaterParameters.glsl"
#include "UnderwaterDistortion.glsl"
#include "UnderwaterBlur.glsl"
#include "UnderwaterOptics.glsl"

void LumaMaterialVertex(inout MaterialVertex V) {}

void LumaMaterialPixel(inout MaterialPixel m) {
    vec2 baseUV = P.screenUV;
    float timeSec = lumaFrame.time.x;

    // Base depth/world for waterline classification
    float baseDevDepth = texture(lumaSceneTextures[kLumaSceneDepth], baseUV).r;
    vec3 baseWorldPos = LumaWorldFromDepth(baseUV, baseDevDepth);
    float pixelMask = ComputeUnderwaterPixelMask(baseUV, baseDevDepth, baseWorldPos);

    if (pixelMask <= 1e-4) {
        m.emissive = texture(lumaSceneTextures[kLumaPostProcessInput0], baseUV).rgb;
        m.opacity = 1.0;
        return;
    }

    // 01 — Ripple Warping & 02 — Lens Distortion
    vec2 warpedUV = ApplyUnderwaterRippleWarping(baseUV, timeSec, pixelMask);
    vec2 finalUV = ApplyUnderwaterLensDistortion(warpedUV, pixelMask);

    // 03 — Scene Sampling (color + spatially consistent depth)
    vec3 sampledColor = texture(lumaSceneTextures[kLumaPostProcessInput0], finalUV).rgb;
    float sampledDevDepth = texture(lumaSceneTextures[kLumaSceneDepth], finalUV).r;
    vec3 sampledWorldPos = LumaWorldFromDepth(finalUV, sampledDevDepth);
    float waterDistance = (sampledDevDepth <= 1e-5)
                              ? max(UwFogEnd(), 50.0)
                              : length(sampledWorldPos - lumaFrame.camPos.xyz);

    // 04 — Edge-Controlled Blur
    vec3 blurredColor = SampleUnderwaterSceneBlurred(finalUV, waterDistance, sampledColor, pixelMask);

    // 05 — Depth Fog + 06 — Water Absorption & Caustics
    vec3 underwaterColor = ApplyUnderwaterFogAndOptics(blurredColor, sampledWorldPos, sampledDevDepth,
                                                       waterDistance, timeSec);

    // 07 — Final Composite (respecting waterline mask)
    vec3 originalColor = texture(lumaSceneTextures[kLumaPostProcessInput0], baseUV).rgb;
    m.emissive = mix(originalColor, underwaterColor, pixelMask);
    m.opacity = 1.0;
}

#endif  // LUMA_WATERSCAPE_UNDERWATER_GLSL
