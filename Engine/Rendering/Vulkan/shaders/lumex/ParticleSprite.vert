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
    vec4 flipbookInfo;  // x = cols, y = rows, z = softFadeDist, w = time
} viewParams;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;
layout(location = 2) out float vNormAge;

const vec2 kQuadOffsets[6] = vec2[](
    vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5),
    vec2(-0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, 0.5)
);

void main() {
    uint pIdx = aliveIndices[gl_InstanceIndex];
    GpuParticle p = particles[pIdx];

    vec2 corner = kQuadOffsets[gl_VertexIndex % 6];
    float rot = p.sizeRotSeed.z;
    float c = cos(rot);
    float s = sin(rot);
    vec2 rotCorner = vec2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);
    vec2 sz = p.sizeRotSeed.xy;

    vec3 worldPos = p.positionAge.xyz
                  + viewParams.camRight.xyz * (rotCorner.x * sz.x)
                  + viewParams.camUp.xyz * (rotCorner.y * sz.y);

    gl_Position = viewParams.viewProj * vec4(worldPos, 1.0);
    vUV = corner + vec2(0.5);
    vColor = p.color;
    vNormAge = clamp(p.positionAge.w / max(p.velocityLife.w, 0.001), 0.0, 1.0);
}
