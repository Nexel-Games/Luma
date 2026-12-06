// ParticleSpriteMaterial.glsl - per-frame sprite shading inputs (set 0,
// binding 3): the frame's view/lighting header followed by one entry per
// emitter sprite material. Entry 0 is the built-in look (soft dot, unlit).
// Mirrors SpriteFrameGpu / SpriteMaterialGpu in VulkanDeferredRenderer.cpp.

#ifndef LUMA_PARTICLE_SPRITE_MATERIAL_GLSL
#define LUMA_PARTICLE_SPRITE_MATERIAL_GLSL

const uint kSpriteNoTexture = 0xFFFFFFFFu;
const uint kSpriteFlagLit = 1u;
const uint kSpriteFlagFrameBlend = 2u;
const uint kSpriteFlagAdditive = 4u;

struct SpriteMaterialGpu {
    uvec4 textures;  // x = colour image index, y = normal image index (kSpriteNoTexture = none),
                     // z = sampler index, w = flags
    vec4 params;     // x = normal strength, y = translucency, z = soft fade (m), w = erosion
    vec4 params2;    // x = emissive strength
};

struct SpriteFrameGpu {
    mat4 invViewProj;
    vec4 cameraPos;         // xyz
    vec4 sunDirIntensity;   // xyz = direction to the sun, w = intensity
    vec4 sunColor;
    vec4 skyZenith;         // xyz, w = IBL intensity
    vec4 skyHorizon;
    vec4 groundColor;
    vec4 viewport;          // xy = size, zw = 1 / size
    vec4 counts;            // x = material count
};

layout(std430, set = 0, binding = 3) readonly buffer SpriteMaterialTable {
    SpriteFrameGpu spriteFrame;
    SpriteMaterialGpu spriteMaterials[];
};

#endif
