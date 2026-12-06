#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require

#include "ParticleSpriteMaterial.glsl"

layout(set = 0, binding = 2) uniform sampler2D uSpriteTex;   // built-in soft dot
layout(set = 0, binding = 4) uniform sampler2D uSceneDepth;  // soft particles

// Bindless material textures (VulkanTextureCache, set 1).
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

#define SPRITE_TEX(image, samplerIndex)     sampler2D(lumaTextures[nonuniformEXT(image)], lumaSamplers[nonuniformEXT(samplerIndex)])

vec4 SampleSheet(uint image, uint samplerIndex, bool blend) {
    vec4 a = texture(SPRITE_TEX(image, samplerIndex), vUV);
    if (!blend) return a;
    return mix(a, texture(SPRITE_TEX(image, samplerIndex), vUVNext), vFrameT);
}

// Hemisphere ambient from the sky colours the deferred IBL also uses.
vec3 SkyAmbient(vec3 n) {
    vec3 sky = mix(spriteFrame.skyHorizon.rgb, spriteFrame.skyZenith.rgb, clamp(n.y, 0.0, 1.0));
    vec3 amb = mix(spriteFrame.groundColor.rgb, sky, smoothstep(-0.35, 0.35, n.y));
    return amb * spriteFrame.skyZenith.w;
}

void main() {
    if (vFluid != 0u) {
        vec2 xy = vUV * 2.0 - 1.0;
        float r2 = dot(xy, xy);
        if (r2 >= 1.0) discard;
        vec3 normal = vec3(xy, sqrt(1.0 - r2));
        vec3 lightDir = normalize(vec3(-0.35, 0.7, 0.6));
        float diffuse = max(dot(normal, lightDir), 0.0);
        float highlight = pow(max(dot(reflect(-lightDir, normal), vec3(0.0, 0.0, 1.0)), 0.0), 36.0);
        vec3 rgb = vColor.rgb * (0.42 + 0.58 * diffuse) +
                   vec3(0.6, 0.8, 1.0) * highlight * 0.65;
        float edge = 1.0 - smoothstep(0.72, 0.98, sqrt(r2));
        float a = vColor.a * edge;
        outColor = vec4(rgb * a, a);  // premultiplied
        return;
    }

    uint materialCount = max(uint(spriteFrame.counts.x), 1u);
    SpriteMaterialGpu m = spriteMaterials[min(vMaterial, materialCount - 1u)];
    uint flags = m.textures.w;
    uint samplerIndex = min(m.textures.z, 11u);
    bool frameBlend = (flags & kSpriteFlagFrameBlend) != 0u;

    vec4 tex = m.textures.x != kSpriteNoTexture
                   ? SampleSheet(m.textures.x, samplerIndex, frameBlend)
                   : texture(uSpriteTex, vLocalUV);

    // Opacity: texture x colour, alpha erosion over life (dissolves thin parts
    // first, like real smoke thinning out), then the end-of-life fade.
    float alpha = tex.a;
    float erosion = m.params.w * vNormAge;
    if (erosion > 0.0) alpha = clamp((alpha - erosion) / max(1.0 - erosion, 1e-3), 0.0, 1.0);
    float fade = 1.0 - smoothstep(0.75, 1.0, vNormAge);
    alpha *= vColor.a * fade;

    // Soft particles: fade where the sprite approaches opaque geometry.
    if (m.params.z > 0.0) {
        vec2 screenUV = gl_FragCoord.xy * spriteFrame.viewport.zw;
        float depth = textureLod(uSceneDepth, screenUV, 0.0).r;
        vec4 sceneH = spriteFrame.invViewProj * vec4(screenUV * 2.0 - 1.0, depth, 1.0);
        vec3 scenePos = sceneH.xyz / max(abs(sceneH.w), 1e-6);
        float sceneDist = length(scenePos - spriteFrame.cameraPos.xyz);
        float fragDist = length(vWorldPos - spriteFrame.cameraPos.xyz);
        alpha *= clamp((sceneDist - fragDist) / m.params.z, 0.0, 1.0);
    }
    if (alpha < 0.002) discard;

    vec3 albedo = tex.rgb * vColor.rgb;
    vec3 emissive = vEmissive.rgb * vEmissive.a * tex.a;
    vec3 rgb;
    if ((flags & kSpriteFlagLit) != 0u) {
        // Tangent-space normal: the normal map (OpenGL convention: +y = up),
        // else a rounded billboard so the puff reads as a volume.
        vec3 nTS;
        if (m.textures.y != kSpriteNoTexture) {
            nTS = SampleSheet(m.textures.y, samplerIndex, frameBlend).xyz * 2.0 - 1.0;
        } else {
            vec2 xy = vLocalUV * 2.0 - 1.0;
            xy.y = -xy.y;
            nTS = vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0)));
        }
        nTS.xy *= m.params.x;
        nTS = normalize(vec3(nTS.xy, max(nTS.z, 1e-3)));
        vec3 toCamera = normalize(spriteFrame.cameraPos.xyz - vWorldPos);
        vec3 T = normalize(vTangent);
        vec3 B = normalize(vBitangent);
        vec3 N = normalize(T * nTS.x + B * nTS.y + toCamera * nTS.z);

        vec3 L = normalize(spriteFrame.sunDirIntensity.xyz);
        vec3 sun = spriteFrame.sunColor.rgb * spriteFrame.sunDirIntensity.w;
        // Wrapped diffuse: participating media never go fully black on the
        // shadow side.
        float wrap = 0.35;
        float diffuse = clamp((dot(N, L) + wrap) / (1.0 + wrap), 0.0, 1.0);
        // Light scattered through the sprite toward the viewer when the sun is
        // behind it; thin (low-alpha) regions transmit the most.
        float behind = pow(clamp(dot(-toCamera, L), 0.0, 1.0), 4.0);
        float transmit = m.params.y * behind * (1.0 - 0.6 * clamp(alpha, 0.0, 1.0));
        vec3 lit = albedo * (SkyAmbient(N) + sun * (diffuse * (1.0 - 0.5 * m.params.y) + transmit));
        rgb = mix(lit, albedo, clamp(m.params2.x, 0.0, 1.0)) + emissive;
    } else {
        rgb = albedo + emissive;
    }
    // Premultiplied output (pipeline blend ONE, ONE_MINUS_SRC_ALPHA).
    bool additive = (flags & kSpriteFlagAdditive) != 0u;
    outColor = vec4(rgb * alpha, additive ? 0.0 : alpha);
}
