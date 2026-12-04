#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 3) in vec2 inUV;

struct MeshParticle {
    mat4 model;
    vec4 color;
    vec4 emissive;
    vec4 matParams; // x = roughness, y = metallic, z = receiveLighting, w = unused
};
layout(std430, set = 0, binding = 0) readonly buffer MeshParticleBuffer {
    MeshParticle particles[];
};

layout(push_constant) uniform MeshParticleParams {
    mat4 viewProj;
    vec4 materialTint;
    vec4 sunDirectionIntensity;
    vec4 ambient; // xyz = ambient, w = firstInstance
} params;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUV;
layout(location = 2) out vec4 vColor;
layout(location = 3) out vec4 vSun;
layout(location = 4) out vec3 vAmbient;
layout(location = 5) out vec3 vWorldPos;
layout(location = 6) out vec4 vEmissive;
layout(location = 7) out vec4 vMatParams;

void main() {
    MeshParticle p = particles[gl_InstanceIndex + uint(params.ambient.w)];
    vec4 wp = p.model * vec4(inPos, 1.0);
    gl_Position = params.viewProj * wp;
    vWorldPos = wp.xyz;
    vNormal = normalize(transpose(inverse(mat3(p.model))) * inNormal);
    vUV = inUV;
    vColor = p.color * params.materialTint;
    vSun = params.sunDirectionIntensity;
    vAmbient = params.ambient.xyz;
    vEmissive = p.emissive;
    vMatParams = p.matParams;
}
