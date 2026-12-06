#version 450
#extension GL_GOOGLE_include_directive : require

#include "ParticleCommon.glsl"

layout(std430, set = 0, binding = 0) readonly buffer ParticleBuffer {
    GpuParticle particles[];
};

layout(std430, set = 0, binding = 1) readonly buffer AliveBuffer {
    uint aliveIndices[];
};

layout(push_constant) uniform SpriteViewParams {
    mat4 viewProj;
    vec4 camRight;
    vec4 camUp;
    vec4 flipbookInfo;  // x = cols, y = rows, z = softFadeDist, w = time (< 0: fluid)
} viewParams;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;
layout(location = 2) out float vNormAge;
layout(location = 3) out vec4 vEmissive;
layout(location = 4) flat out uint vFluid;
layout(location = 5) out vec2 vUVNext;      // next flipbook frame (frame blending)
layout(location = 6) out vec2 vLocalUV;     // 0..1 across the quad, v down
layout(location = 7) out vec3 vWorldPos;
layout(location = 8) out vec3 vTangent;     // world direction of +u
layout(location = 9) out vec3 vBitangent;   // world direction of image "up" (-v)
layout(location = 10) flat out uint vMaterial;
layout(location = 11) out float vFrameT;

const vec2 kQuadOffsets[6] = vec2[](
    vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5),
    vec2(-0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, 0.5)
);

vec2 TileUV(float frame, float cols, float rows, vec2 local) {
    float col = mod(frame, cols);
    float row = floor(frame / cols);
    return (vec2(col, row) + local) / vec2(cols, rows);
}

void main() {
    uint pIdx = aliveIndices[gl_InstanceIndex];
    GpuParticle p = particles[pIdx];

    vec2 corner = kQuadOffsets[gl_VertexIndex % 6];
    float rot = p.sizeRotSeed.z;
    float c = cos(rot);
    float s = sin(rot);
    vec2 rotCorner = vec2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);
    // The fluid pass integrates a smooth kernel across several neighbors.
    bool fluidSprite = viewParams.flipbookInfo.w < 0.0;
    vec2 sz = p.sizeRotSeed.xy * (fluidSprite ? 3.2 : 1.0);

    vec3 worldPos = p.positionAge.xyz
                  + viewParams.camRight.xyz * (rotCorner.x * sz.x)
                  + viewParams.camUp.xyz * (rotCorner.y * sz.y);

    gl_Position = viewParams.viewProj * vec4(worldPos, 1.0);

    vFluid = fluidSprite ? 1u : 0u;
    // velocityLife.w carries the sprite material index (0 = built-in look).
    // (Also used by the fluid density pass, whose set 0 has no material table:
    // the fragment shader clamps the index.)
    vMaterial = fluidSprite ? 0u : uint(max(p.velocityLife.w, 0.0) + 0.5);

    // Image space: u right, v down (row 0 of the texture is the top of the sprite).
    vec2 local = vec2(corner.x + 0.5, 0.5 - corner.y);
    vLocalUV = local;
    vec2 uv = fluidSprite ? corner + vec2(0.5) : local;
    vec2 uvNext = uv;
    vFrameT = 0.0;
    float cols = fluidSprite ? 1.0 : max(1.0, p.custom0.x);
    float rows = fluidSprite ? 1.0 : max(1.0, p.custom0.y);
    float totalFrames = cols * rows;
    if (!fluidSprite && totalFrames > 1.5) {
        // sizeRotSeed.w is the continuous sub-image index in [0, totalFrames),
        // computed on the CPU (FlipbookSubImageIndex). Floor to the tile.
        float index = clamp(p.sizeRotSeed.w, 0.0, totalFrames - 1e-3);
        float frame = floor(index);
        // custom0.z = fps: > 0 loops (wrap to frame 0), 0 plays once over life.
        float next = p.custom0.z > 0.0 ? mod(frame + 1.0, totalFrames)
                                       : min(frame + 1.0, totalFrames - 1.0);
        uv = TileUV(frame, cols, rows, local);
        uvNext = TileUV(next, cols, rows, local);
        vFrameT = index - frame;
    }

    vUV = uv;
    vUVNext = uvNext;
    vColor = p.color;
    vNormAge = fluidSprite ? 0.0 : clamp(p.positionAge.w, 0.0, 1.0);
    vEmissive = fluidSprite ? vec4(0.0) : vec4(p.velocityLife.xyz, p.custom0.w);
    vWorldPos = worldPos;
    vTangent = viewParams.camRight.xyz * c + viewParams.camUp.xyz * s;
    vBitangent = -viewParams.camRight.xyz * s + viewParams.camUp.xyz * c;
}
