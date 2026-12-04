#version 450
#extension GL_GOOGLE_include_directive : require

#include "ParticleCommon.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(std430, set = 0, binding = 0) readonly buffer ParticleBuffer {
    GpuParticle particles[];
};

layout(std430, set = 0, binding = 1) readonly buffer AliveBuffer {
    uint aliveIndices[];
};

layout(push_constant) uniform MeshParticleParams {
    mat4 viewProj;
} params;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUV;
layout(location = 2) out vec4 vColor;

void main() {
    uint pIdx = aliveIndices[gl_InstanceIndex];
    GpuParticle p = particles[pIdx];
    float scale = max(p.sizeRotSeed.x, 0.01);
    vec3 worldPos = p.positionAge.xyz + inPos * scale;
    gl_Position = params.viewProj * vec4(worldPos, 1.0);
    vNormal = inNormal;
    vUV = inUV;
    vColor = p.color;
}
