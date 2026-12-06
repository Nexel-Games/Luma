#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require

// Heat haze: the sprite is a refraction field. It re-samples the lit scene
// (a copy taken after the volumetric pass) through a rising, churning noise
// offset; the sprite's opacity (texture alpha x colour alpha x life fade)
// masks the strength, so edges blend seamlessly into the undistorted scene.

#include "ParticleSpriteMaterial.glsl"

layout(set = 0, binding = 2) uniform sampler2D uSpriteTex;   // built-in soft dot
layout(set = 0, binding = 5) uniform sampler2D uSceneColor;  // lit scene copy

layout(set = 1, binding = 0) uniform texture2D lumaTextures[];
layout(set = 1, binding = 1) uniform sampler lumaSamplers[12];

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in float vNormAge;
layout(location = 3) in vec4 vEmissive;
layout(location = 4) flat in uint vFluid;
layout(location = 5) in vec2 vUVNext;
layout(location = 6) in vec2 vLocalUV;
layout(location = 7) in vec3 vWorldPos;
layout(location = 8) in vec3 vTangent;
layout(location = 9) in vec3 vBitangent;
layout(location = 10) flat in uint vMaterial;
layout(location = 11) in float vFrameT;

layout(location = 0) out vec4 outColor;

float Hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float ValueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = Hash(i);
    float b = Hash(i + vec2(1.0, 0.0));
    float c = Hash(i + vec2(0.0, 1.0));
    float d = Hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Two-octave signed noise vector field.
vec2 Turbulence(vec2 p) {
    vec2 n = vec2(ValueNoise(p), ValueNoise(p + vec2(17.3, 9.1))) - 0.5;
    n += 0.5 * (vec2(ValueNoise(p * 2.07 + 4.2), ValueNoise(p * 2.07 + vec2(31.7, 2.9))) - 0.5);
    return n;
}

void main() {
    uint materialCount = max(uint(spriteFrame.counts.x), 1u);
    SpriteMaterialGpu m = spriteMaterials[min(vMaterial, materialCount - 1u)];

    float mask = m.textures.x != kSpriteNoTexture
                     ? texture(sampler2D(lumaTextures[nonuniformEXT(m.textures.x)],
                                         lumaSamplers[nonuniformEXT(min(m.textures.z, 11u))]), vUV).a
                     : texture(uSpriteTex, vLocalUV).a;
    float fade = smoothstep(0.0, 0.15, vNormAge) * (1.0 - smoothstep(0.7, 1.0, vNormAge));
    mask *= vColor.a * fade;
    if (mask < 0.002) discard;

    // Noise lives in world space on the sprite plane (so it does not swim
    // with the camera) and rises over time like convecting hot air.
    float time = spriteFrame.counts.y;
    float speed = m.params2.z;
    vec2 planar = vec2(dot(vWorldPos, normalize(vTangent)), dot(vWorldPos, normalize(vBitangent)));
    vec2 p = planar * 6.0 + vec2(0.0, -time * speed * 2.5);
    vec2 offset = Turbulence(p) + 0.6 * Turbulence(p * 0.45 + vec2(5.1, -time * speed));

    // Strength is in screen space, attenuated with distance so far fires
    // shimmer less than near ones.
    float dist = length(vWorldPos - spriteFrame.cameraPos.xyz);
    float strength = m.params2.y * 0.018 * mask / max(dist * 0.15, 1.0);
    vec2 screenUV = gl_FragCoord.xy * spriteFrame.viewport.zw;
    vec2 uv = clamp(screenUV + offset * strength, vec2(0.0), vec2(1.0));
    float a = clamp(mask * 1.5, 0.0, 1.0);
    outColor = vec4(textureLod(uSceneColor, uv, 0.0).rgb * a, a);  // premultiplied
}
