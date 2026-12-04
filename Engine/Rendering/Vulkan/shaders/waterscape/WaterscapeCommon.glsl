// WaterscapeCommon.glsl - Shared Waterscape parameter slots, depth reconstruction,
// and flow-advected UV helpers. Reuses material_params.glsl & material_frame.glsl.

#ifndef LUMA_WATERSCAPE_COMMON_GLSL
#define LUMA_WATERSCAPE_COMMON_GLSL

#include "../material_params.glsl"

// Parameter block layout (MP(0)..MP(4)):
//   MP(0): rgb = absorption sigma_a, a = waterDepth
//   MP(1): rgb = scattering color,  a = refractionIndex (default 1.333)
//   MP(2): x = reflectionIntensity, y = reflectionRoughness, z = surfaceTurbulence, w = flowSpeed
//   MP(3): xy = flowDirection, z = shorelineFoamDistance, w = shorelineBlendDistance
//   MP(4): rgb = underwaterFogColor, a = underwaterFogDensity

vec3 WsAbsorption()        { return max(MP(0).rgb, vec3(0.001)); }
float WsMaxDepth()         { return max(MP(0).a, 0.1); }
vec3 WsScattering()        { return max(MP(1).rgb, vec3(0.0)); }
float WsIOR()              { return max(MP(1).a, 1.0); }
float WsReflectionInt()    { return max(MP(2).x, 0.0); }
float WsRoughness()        { return clamp(MP(2).y, 0.02, 1.0); }
float WsTurbulence()       { return clamp(MP(2).z, 0.0, 1.0); }
float WsFlowSpeed()        { return MP(2).w; }
vec2 WsFlowDir()           {
    vec2 d = MP(3).xy;
    float len = length(d);
    return len > 1e-4 ? (d / len) : vec2(1.0, 0.0);
}
float WsShoreFoamDist()    { return max(MP(3).z, 0.0); }
float WsShoreBlendDist()   { return max(MP(3).w, 0.05); }
vec3 WsUnderwaterFogCol()  { return MP(4).rgb; }
float WsUnderwaterFogDen() { return max(MP(4).a, 0.0); }

// Reconstructs world-space position from the scene depth buffer at screenUV.
vec3 WaterscapeSceneWorldPos(vec2 screenUV) {
    float devDepth = texture(lumaSceneTextures[kLumaSceneDepth], clamp(screenUV, vec2(0.0), vec2(1.0))).r;
    vec4 ndc = vec4(screenUV * 2.0 - 1.0, devDepth, 1.0);
    vec4 worldH = lumaFrame.invViewProj * ndc;
    return worldH.xyz / max(abs(worldH.w), 1e-5);
}

// Optical path length from the water surface to the scene geometry behind it.
float WaterscapeOpticalDepth(vec2 screenUV, vec3 surfaceWorldPos) {
    float devDepth = texture(lumaSceneTextures[kLumaSceneDepth], clamp(screenUV, vec2(0.0), vec2(1.0))).r;
    if (devDepth <= 1e-5) {
        return WsMaxDepth();  // far plane / sky
    }
    vec3 sceneWorld = WaterscapeSceneWorldPos(screenUV);
    return max(length(sceneWorld - surfaceWorldPos), 0.0);
}

// Vertical water column thickness above the submerged floor.
float WaterscapeVerticalDepth(vec2 screenUV, vec3 surfaceWorldPos) {
    float devDepth = texture(lumaSceneTextures[kLumaSceneDepth], clamp(screenUV, vec2(0.0), vec2(1.0))).r;
    if (devDepth <= 1e-5) return WsMaxDepth();
    vec3 sceneWorld = WaterscapeSceneWorldPos(screenUV);
    return max(surfaceWorldPos.y - sceneWorld.y, 0.0);
}

vec2 WaterscapeFlowUV(vec2 worldXZ, vec2 flowDir, float flowSpeed, float timeSec, float scale) {
    return worldXZ * scale - flowDir * (flowSpeed * timeSec * 0.15);
}

#endif  // LUMA_WATERSCAPE_COMMON_GLSL
